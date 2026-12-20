"""CTC training / finetuning loop with checkpointing, early stopping and JSONL logs.

Implements the capabilities required by plan 5.4: initialization, pretrained weight
loading, layer freezing, full finetuning, learning-rate scheduling, mixed precision
(when a CUDA device is present), checkpoint saving, training logs, validation
evaluation, early stopping and experiment comparison.
"""

from __future__ import annotations

import json
import time
from dataclasses import asdict, dataclass, field
from pathlib import Path

import torch
import torch.nn as nn
from torch.utils.data import ConcatDataset, DataLoader, WeightedRandomSampler

from training.datasets.classroom_dataset import (Charset, UnifiedLineDataset,
                                                 resolve_manifest)
from training.datasets.torch_dataset import NUM_CLASSES, LineDataset, collate
from training.models import build_model, count_parameters


@dataclass
class TrainConfig:
    experiment: str = "experiment"
    arch: str = "crnn"  # crnn | svtr | transformer_ctc
    data_root: str = "OCRProData/TrainingData/handwriting_v1"
    # Unified JSONL dataset (stage 4): directory containing train.jsonl/val.jsonl/test.jsonl
    # produced by tools/datasets/make_splits.py; when set, data_root/train_split are unused.
    unified_manifest: str = ""
    charset_path: str = ""
    line_max_width: int = 640
    # Additional unified manifest dirs mixed into training with equal expected share
    # (domain-balanced replay across datasets, e.g. IAM English + HWDB2 Chinese).
    # Each entry: "dir" or "dir:weight". Epoch length = samples_per_epoch when set.
    mixed_unified_manifests: list[str] = field(default_factory=list)
    # 0 = full dataset per epoch. If >0 and smaller than the dataset, each epoch
    # draws this many samples without replacement (new random subset every epoch).
    samples_per_epoch: int = 0
    # Light offline augmentation for training rows (§4.3); None = disabled.
    # Seed comes from `seed` so runs stay reproducible; recorded in summary.
    augment_train: bool = False
    train_split: str = "pretrain_train"
    # Optional extra splits mixed into each epoch with equal expected sample share
    # (domain-balanced replay: e.g. mix print lines into a handwriting finetune so the
    # printed domain is not forgotten). Empty list = plain single-split training.
    mixed_train_splits: list[str] = field(default_factory=list)
    val_splits: list[str] = field(default_factory=lambda: ["val_print"])
    epochs: int = 10
    batch_size: int = 16
    lr: float = 1e-3
    weight_decay: float = 1e-4
    hidden: int = 192
    freeze_backbone: bool = False
    init_checkpoint: str = ""
    # Full resume: model + optimizer + scheduler state; training continues at the
    # checkpoint's epoch + 1 up to `epochs` (total target epoch count).
    resume_checkpoint: str = ""
    lr_schedule: str = "cosine"  # cosine | step | none
    warmup_epochs: int = 0
    early_stopping_patience: int = 4
    grad_clip: float = 5.0
    seed: int = 20261219
    num_threads: int = 0
    amp: bool = True  # only effective on CUDA
    out_dir: str = "OCRProData/TrainingRuns"


def greedy_decode(logits: torch.Tensor, index_to_char: list[str]) -> list[str]:
    """CTC greedy decode of [N, T, C] logits (blank index 0)."""
    best = logits.argmax(dim=2).cpu().numpy()
    texts = []
    for row in best:
        chars = []
        previous = 0
        for idx in row:
            if idx != 0 and idx != previous:
                chars.append(index_to_char[idx] if idx < len(index_to_char) else "")
            previous = idx
        texts.append("".join(chars))
    return texts


def edit_distance(a: str, b: str) -> int:
    if len(a) < len(b):
        a, b = b, a
    prev = list(range(len(b) + 1))
    for i, ca in enumerate(a, 1):
        cur = [i]
        for j, cb in enumerate(b, 1):
            cur.append(min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (ca != cb)))
        prev = cur
    return prev[-1]


def build_index_to_char() -> list[str]:
    from training.datasets.synthetic_lines import CHARS
    return [""] + list(CHARS) + [" "]


@torch.no_grad()
def script_group(text: str) -> str:
    """zh | en | mixed | symbols (script statistics, matches tools/evaluate_language)."""
    has_cjk = has_latin = False
    for ch in text:
        if "\u4e00" <= ch <= "\u9fff" or "\u3000" <= ch <= "\u303f" or "\uff00" <= ch <= "\uffef":
            has_cjk = True
        elif ch.isascii() and ch.isalpha():
            has_latin = True
    if has_cjk and has_latin:
        return "mixed"
    if has_cjk:
        return "zh"
    if has_latin:
        return "en"
    return "symbols"


def evaluate(model: nn.Module, loader: DataLoader, device: torch.device,
             index_to_char: list[str], predictions_out=None) -> dict:
    model.eval()
    total_chars = total_edits = 0
    exact = samples = 0
    per_group: dict[str, dict] = {}
    import json as _json
    sample_index = 0
    for images, targets, lengths, texts in loader:
        logits = model(images.to(device))
        preds = greedy_decode(logits, index_to_char)
        for pred, ref in zip(preds, texts):
            samples += 1
            ref_n = ref.replace(" ", "")
            pred_n = pred.replace(" ", "")
            total_chars += len(ref_n)
            edits = edit_distance(ref_n, pred_n)
            total_edits += edits
            if pred_n == ref_n:
                exact += 1
            group = script_group(ref_n)
            stats = per_group.setdefault(group, {"samples": 0, "ref_chars": 0, "edits": 0})
            stats["samples"] += 1
            stats["ref_chars"] += len(ref_n)
            stats["edits"] += edits
            if predictions_out is not None:
                predictions_out.write(_json.dumps({
                    "sample_index": sample_index, "reference": ref, "prediction": pred,
                    "edits": edits, "ref_len": len(ref_n), "language": group,
                }, ensure_ascii=False) + "\n")
            sample_index += 1
    languages = {
        group: {
            "samples": stats["samples"],
            "cer": round(stats["edits"] / stats["ref_chars"], 4) if stats["ref_chars"] else None,
            "ref_chars": stats["ref_chars"],
        }
        for group, stats in sorted(per_group.items())
    }
    return {
        "samples": samples,
        "cer": round(total_edits / total_chars, 4) if total_chars else None,
        "line_exact_match": round(exact / samples, 4) if samples else None,
        "ref_chars": total_chars,
        "languages": languages,
    }


def build_train_loader(root: Path, config: TrainConfig) -> tuple[DataLoader, int]:
    """Builds the training loader.

    Without `mixed_train_splits` this is a plain shuffled loader over `train_split`.
    With `mixed_train_splits`, all splits are concatenated and sampled with balanced
    weights so every split contributes the same expected number of samples per epoch;
    the epoch length stays equal to the primary split size, keeping epoch counts
    comparable with single-split runs.
    """
    if not config.mixed_train_splits:
        dataset = LineDataset(root, config.train_split)
        loader = DataLoader(dataset, batch_size=config.batch_size, shuffle=True,
                            collate_fn=collate, num_workers=0, drop_last=False)
        return loader, len(dataset)
    splits = [config.train_split, *config.mixed_train_splits]
    datasets = [LineDataset(root, split) for split in splits]
    sizes = [len(d) for d in datasets]
    epoch_samples = sizes[0]
    per_split = epoch_samples / float(len(datasets))
    weights: list[float] = []
    for size in sizes:
        weights.extend([per_split / float(size)] * size)
    sampler = WeightedRandomSampler(weights, num_samples=epoch_samples, replacement=True)
    concat = ConcatDataset(datasets)
    loader = DataLoader(concat, batch_size=config.batch_size, sampler=sampler, collate_fn=collate,
                        num_workers=0, drop_last=False)
    return loader, epoch_samples


def run_training(config: TrainConfig) -> dict:
    torch.manual_seed(config.seed)
    if config.num_threads > 0:
        torch.set_num_threads(config.num_threads)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    use_amp = bool(config.amp and device.type == "cuda")

    root = Path(config.data_root)
    charset: Charset | None = None
    if config.unified_manifest:
        if config.mixed_train_splits:
            raise ValueError("mixed_train_splits is not supported with unified_manifest")
        if not config.charset_path:
            raise ValueError("charset_path is required when unified_manifest is set")
        charset = Charset.load(config.charset_path)
        unified_dir = Path(config.unified_manifest)
        train_ds = UnifiedLineDataset(
            resolve_manifest(unified_dir, config.train_split), charset,
            max_width=config.line_max_width,
            augment_config={"seed": config.seed} if config.augment_train else None)
        epoch_limit = int(config.samples_per_epoch or 0)
        extra_dirs = list(config.mixed_unified_manifests or [])
        if extra_dirs:
            if config.mixed_train_splits:
                raise ValueError("mixed_train_splits cannot be combined with mixed_unified_manifests")
            datasets = [train_ds]
            parsed = []
            for entry in extra_dirs:
                if ":" in entry:
                    path, w = entry.rsplit(":", 1)
                    parsed.append((Path(path), float(w)))
                else:
                    parsed.append((Path(entry), None))
            specified = [w for _, w in parsed if w is not None]
            if specified and len(specified) != len(parsed):
                raise ValueError("mix either all entries with weights or none")
            if specified:
                total = sum(specified)
                extra_shares = [w / total for w in specified]
            else:
                extra_shares = [1.0 / len(parsed) for _ in parsed]
            # Extra datasets share `sum(extra_shares)` of each epoch; the primary
            # dataset gets the remainder so total expected weight is exactly 1.0.
            weights_per_dataset: list[list[float]] = []
            for (extra_path, _), share in zip(parsed, extra_shares):
                extra_ds = UnifiedLineDataset(resolve_manifest(extra_path, config.train_split),
                                              charset, max_width=config.line_max_width)
                datasets.append(extra_ds)
                weights_per_dataset.append([share / len(extra_ds)] * len(extra_ds))
            primary_share = 1.0 - sum(extra_shares)
            weights_per_dataset.insert(0, [primary_share / len(datasets[0])] * len(datasets[0]))
            concat = ConcatDataset(datasets)
            flat_weights = [w for ws in weights_per_dataset for w in ws]
            num = epoch_limit if 0 < epoch_limit < len(concat) else len(concat)
            sampler = WeightedRandomSampler(flat_weights, num_samples=num, replacement=True)
            train_loader = DataLoader(concat, batch_size=config.batch_size, sampler=sampler,
                                      collate_fn=collate, num_workers=0, drop_last=False)
            train_samples = num
        elif 0 < epoch_limit < len(train_ds):
            from torch.utils.data import RandomSampler
            sampler = RandomSampler(train_ds, replacement=False, num_samples=epoch_limit)
            train_loader = DataLoader(train_ds, batch_size=config.batch_size, sampler=sampler,
                                      collate_fn=collate, num_workers=0, drop_last=False)
            train_samples = epoch_limit
        else:
            train_loader = DataLoader(train_ds, batch_size=config.batch_size, shuffle=True,
                                      collate_fn=collate, num_workers=0, drop_last=False)
            train_samples = len(train_ds)
        val_loaders = {
            split: DataLoader(
                UnifiedLineDataset(resolve_manifest(unified_dir, split), charset,
                                   max_width=config.line_max_width),
                batch_size=config.batch_size, shuffle=False, collate_fn=collate)
            for split in config.val_splits
        }
        num_classes = charset.num_classes
        index_to_char = charset.index_to_char
    else:
        train_loader, train_samples = build_train_loader(root, config)
        val_loaders = {split: DataLoader(LineDataset(root, split), batch_size=config.batch_size,
                                         shuffle=False, collate_fn=collate)
                       for split in config.val_splits}
        num_classes = NUM_CLASSES
        index_to_char = build_index_to_char()

    model = build_model(config.arch, num_classes, hidden=config.hidden).to(device)
    if config.init_checkpoint:
        state = torch.load(config.init_checkpoint, map_location="cpu")
        model.load_state_dict(state["model"])
    if config.freeze_backbone:
        model.freeze_backbone(True)

    trainable = [p for p in model.parameters() if p.requires_grad]
    optimizer = torch.optim.AdamW(trainable, lr=config.lr, weight_decay=config.weight_decay)
    if config.lr_schedule == "cosine":
        scheduler = torch.optim.lr_scheduler.CosineAnnealingLR(optimizer, T_max=config.epochs)
    elif config.lr_schedule == "step":
        scheduler = torch.optim.lr_scheduler.StepLR(optimizer, step_size=max(1, config.epochs // 3),
                                                    gamma=0.3)
    else:
        scheduler = None
    criterion = nn.CTCLoss(blank=0, zero_infinity=True)
    scaler = torch.amp.GradScaler("cuda", enabled=use_amp)

    out_dir = Path(config.out_dir) / config.experiment
    out_dir.mkdir(parents=True, exist_ok=True)
    log_path = out_dir / "train_log.jsonl"

    history = []
    best = {"cer": float("inf"), "epoch": -1}
    patience = 0
    start_epoch = 0
    if config.resume_checkpoint:
        state = torch.load(config.resume_checkpoint, map_location="cpu")
        saved_arch = (state.get("config") or {}).get("arch", "crnn")
        if saved_arch != config.arch:
            raise ValueError(
                f"resume checkpoint arch '{saved_arch}' does not match config arch '{config.arch}'"
            )
        if int(state.get("num_classes", NUM_CLASSES)) != num_classes:
            raise ValueError(
                f"resume checkpoint num_classes {state.get('num_classes')} != {num_classes} "
                "(charset changed?)"
            )
        model.load_state_dict(state["model"])
        if state.get("optimizer") is not None:
            optimizer.load_state_dict(state["optimizer"])
        if scheduler is not None and state.get("scheduler") is not None:
            scheduler.load_state_dict(state["scheduler"])
        start_epoch = int(state.get("epoch", -1)) + 1
        best = state.get("best", best)
        patience = int(state.get("patience", 0))
        if log_path.is_file():
            for line in log_path.read_text(encoding="utf-8").splitlines():
                try:
                    history.append(json.loads(line))
                except json.JSONDecodeError:
                    pass
    started = time.time()
    for epoch in range(start_epoch, config.epochs):
        model.train()
        epoch_loss = 0.0
        batches = 0
        epoch_start = time.time()
        for images, targets, lengths, _ in train_loader:
            images = images.to(device)
            targets = targets.to(device)
            optimizer.zero_grad(set_to_none=True)
            with torch.amp.autocast("cuda", enabled=use_amp):
                logits = model(images)
                log_probs = logits.log_softmax(dim=2).permute(1, 0, 2)  # [T, N, C]
                input_lengths = torch.full((images.shape[0],), logits.shape[1], dtype=torch.long)
                loss = criterion(log_probs, targets, input_lengths, lengths)
            scaler.scale(loss).backward()
            if config.grad_clip > 0:
                scaler.unscale_(optimizer)
                torch.nn.utils.clip_grad_norm_(trainable, config.grad_clip)
            scaler.step(optimizer)
            scaler.update()
            epoch_loss += float(loss.item())
            batches += 1
        if scheduler is not None:
            scheduler.step()
        metrics = {split: evaluate(model, loader, device, index_to_char)
                   for split, loader in val_loaders.items()}
        primary_split = config.val_splits[0]
        primary_cer = metrics[primary_split]["cer"]
        record = {
            "epoch": epoch,
            "loss": round(epoch_loss / max(1, batches), 5),
            "lr": round(optimizer.param_groups[0]["lr"], 8),
            "seconds": round(time.time() - epoch_start, 2),
            "val": metrics,
        }
        history.append(record)
        with open(log_path, "a", encoding="utf-8") as fh:
            fh.write(json.dumps(record, ensure_ascii=False) + "\n")
        checkpoint = {"model": model.state_dict(), "config": asdict(config), "epoch": epoch,
                      "num_classes": num_classes, "arch": config.arch,
                      "charset_path": config.charset_path,
                      "charset_version": charset.version if charset else "synthetic_v1",
                      "optimizer": optimizer.state_dict(),
                      "scheduler": scheduler.state_dict() if scheduler is not None else None,
                      "best": dict(best), "patience": patience}
        torch.save(checkpoint, out_dir / "last.pt")
        if primary_cer is not None and primary_cer < best["cer"]:
            best = {"cer": primary_cer, "epoch": epoch}
            checkpoint["best"] = dict(best)
            torch.save(checkpoint, out_dir / "best.pt")
            patience = 0
        else:
            patience += 1
            if config.early_stopping_patience and patience >= config.early_stopping_patience:
                break

    summary = {
        "experiment": config.experiment,
        "device": str(device),
        "amp": use_amp,
        "arch": config.arch,
        "augment_train": config.augment_train,
        "num_classes": num_classes,
        "charset_version": charset.version if charset else "synthetic_v1",
        "parameters": count_parameters(model),
        "trainable_parameters": sum(p.numel() for p in trainable),
        "train_samples": train_samples,
        "epochs_run": len(history),
        "best": best,
        "final": history[-1] if history else None,
        "elapsed_s": round(time.time() - started, 2),
        "config": asdict(config),
        "history": history,
    }
    (out_dir / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=1),
                                          encoding="utf-8")
    return summary
