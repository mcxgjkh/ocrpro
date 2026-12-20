import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

import torch  # noqa: E402

from training.datasets.synthetic_lines import CHARS, metadata_character, num_classes  # noqa: E402
from training.datasets.torch_dataset import (NUM_CLASSES, SPACE_INDEX, collate,  # noqa: E402
                                             encode_text)
from training.models.ctc_crnn import CtcCrnn, count_parameters  # noqa: E402
from training.models import build_model, count_parameters  # noqa: E402
from training.train.ctc_trainer import (TrainConfig, build_index_to_char,  # noqa: E402
                                        build_train_loader, edit_distance, evaluate,
                                        greedy_decode, run_training)


class TrainingPipelineTest(unittest.TestCase):
    def test_alphabet_matches_engine_contract(self):
        # C++ build_ppocr_alphabet: blank + metadata lines + space.
        self.assertEqual(num_classes(), len(CHARS) + 2)
        self.assertEqual(NUM_CLASSES, num_classes())
        self.assertEqual(len(metadata_character().splitlines()), len(CHARS))

    def test_encode_text_maps_blank_zero_and_space_last(self):
        self.assertEqual(encode_text("ab"), [encode_text("a")[0], encode_text("b")[0]])
        self.assertEqual(encode_text(" ")[0], SPACE_INDEX)
        self.assertNotIn(0, encode_text("定律 F=ma"))

    def test_model_forward_shape_and_time_stride(self):
        model = CtcCrnn(NUM_CLASSES, hidden=64)
        out = model(torch.randn(2, 3, 48, 320))
        self.assertEqual(tuple(out.shape), (2, 80, NUM_CLASSES))
        self.assertGreater(count_parameters(model), 0)

    def test_freeze_backbone_stops_gradients(self):
        model = CtcCrnn(NUM_CLASSES, hidden=32)
        model.freeze_backbone(True)
        self.assertTrue(all(not p.requires_grad for p in model.backbone.parameters()))
        self.assertTrue(any(p.requires_grad for p in model.rnn.parameters()))
        model.freeze_backbone(False)
        self.assertTrue(all(p.requires_grad for p in model.backbone.parameters()))

    def test_greedy_decode_collapses_repeats_and_blanks(self):
        index_to_char = build_index_to_char()
        logits = torch.full((1, 6, NUM_CLASSES), -10.0)
        a_idx = encode_text("a")[0]
        logits[0, 0, 0] = 10.0     # blank
        logits[0, 1, a_idx] = 10.0
        logits[0, 2, a_idx] = 10.0  # repeat -> collapsed
        logits[0, 3, 0] = 10.0
        logits[0, 4, a_idx] = 10.0  # after blank -> emitted again
        logits[0, 5, 0] = 10.0
        self.assertEqual(greedy_decode(logits, index_to_char), ["aa"])

    def test_edit_distance(self):
        self.assertEqual(edit_distance("abc", "abc"), 0)
        self.assertEqual(edit_distance("abc", "abd"), 1)
        self.assertEqual(edit_distance("", "abc"), 3)

    def test_evaluate_reports_cer_on_dummy_loader(self):
        model = CtcCrnn(NUM_CLASSES, hidden=32)
        batch = collate([(torch.zeros(3, 48, 64), torch.tensor([1, 2]), "ab")])
        loader = [batch]
        metrics = evaluate(model, loader, torch.device("cpu"), build_index_to_char())
        self.assertEqual(metrics["samples"], 1)
        self.assertEqual(metrics["ref_chars"], 2)
        self.assertIsNotNone(metrics["cer"])

    def test_train_config_defaults_are_serializable(self):
        cfg = TrainConfig(experiment="t", epochs=1)
        data = json.loads(json.dumps(cfg.__dict__))
        self.assertEqual(data["experiment"], "t")
        self.assertEqual(data["lr_schedule"], "cosine")

    def test_domain_balanced_mixed_loader_weights(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            manifest = {"samples": []}
            for i in range(6):
                manifest["samples"].append({"id": f"h{i}", "split": "hand",
                                            "image": f"images/h{i}.png", "text": "a"})
            for i in range(2):
                manifest["samples"].append({"id": f"p{i}", "split": "print",
                                            "image": f"images/p{i}.png", "text": "b"})
            (root / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
            cfg = TrainConfig(experiment="t", data_root=str(root), train_split="hand",
                              mixed_train_splits=["print"], epochs=1, batch_size=2)
            loader, epoch_samples = build_train_loader(root, cfg)
            self.assertEqual(epoch_samples, 6)
            weights = loader.sampler.weights
            self.assertEqual(len(weights), 8)
            self.assertAlmostEqual(float(sum(weights[:6])), 3.0, places=6)
            self.assertAlmostEqual(float(sum(weights[6:])), 3.0, places=6)
            self.assertEqual(len(list(loader.sampler)), 6)
            plain_loader, plain_samples = build_train_loader(
                root, TrainConfig(experiment="p", data_root=str(root), train_split="hand"))
            self.assertEqual(plain_samples, 6)
            self.assertFalse(isinstance(plain_loader.sampler, torch.utils.data.WeightedRandomSampler))

    def test_candidate_architectures_forward_shapes_and_sizes(self):
        inputs = torch.randn(2, 3, 48, 320)
        expected_steps = {"crnn": 80, "svtr": 240, "svtr_lite": 120, "transformer_ctc": 80}
        sizes = {}
        for arch, steps in expected_steps.items():
            model = build_model(arch, NUM_CLASSES)
            out = model(inputs)
            self.assertEqual(tuple(out.shape), (2, steps, NUM_CLASSES), arch)
            sizes[arch] = count_parameters(model)
        self.assertEqual(min(sizes, key=sizes.get), "svtr_lite")
        self.assertTrue(all(v > 500_000 for v in sizes.values()))

    def test_resume_checkpoint_continues_and_detects_arch_mismatch(self):
        from PIL import Image

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "img").mkdir()
            samples = []
            for i, text in enumerate(["我", "一", "我", "一"]):
                split = "train" if i < 4 else "val"
                path = root / "img" / f"s{i}.png"
                Image.new("RGB", (72, 48), (255, 255, 255)).save(path)
                samples.append({"id": f"s{i}", "split": split, "image": f"img/s{i}.png", "text": text})
            for i in range(2):
                path = root / "img" / f"v{i}.png"
                Image.new("RGB", (72, 48), (255, 255, 255)).save(path)
                samples.append({"id": f"v{i}", "split": "val", "image": f"img/v{i}.png", "text": "我"})
            (root / "manifest.json").write_text(json.dumps({"samples": samples}), encoding="utf-8")
            base = dict(arch="crnn", hidden=16, data_root=str(root), train_split="train",
                        val_splits=["val"], batch_size=2, num_threads=1,
                        early_stopping_patience=0, out_dir=str(root / "runs"), seed=7)
            first = run_training(TrainConfig(experiment="r1", epochs=1, **base))
            self.assertEqual(first["epochs_run"], 1)
            self.assertEqual(first["arch"], "crnn")
            last = root / "runs" / "r1" / "last.pt"
            second = run_training(TrainConfig(experiment="r1", epochs=2, resume_checkpoint=str(last), **base))
            # history is restored and appended: epoch 0 (before) + epoch 1 (after resume)
            self.assertEqual(second["epochs_run"], 2)
            self.assertEqual([h["epoch"] for h in second["history"]], [0, 1])
            with self.assertRaises(ValueError):
                mismatch = dict(base)
                mismatch["arch"] = "svtr"
                run_training(TrainConfig(experiment="r2", epochs=2, resume_checkpoint=str(last),
                                         **mismatch))

    def test_unified_dataset_charset_and_training_smoke(self):
        from PIL import Image

        from training.datasets.classroom_dataset import Charset, UnifiedLineDataset

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "lines").mkdir()
            charset_path = root / "charset.json"
            charset_path.write_text(json.dumps({"name": "t", "version": "9.9",
                                                "characters": "我a"}, ensure_ascii=False),
                                    encoding="utf-8")
            charset = Charset.load(charset_path)
            self.assertEqual(charset.num_classes, 4)
            ids, unknown = charset.encode("我 a?")
            self.assertEqual(ids, [1, 3, 2])
            self.assertEqual(unknown, ["?"])
            for split in ("train", "val"):
                rows = []
                for i in range(2):
                    name = f"lines/{split}_{i}.png"
                    Image.new("RGB", (64, 48), (255, 255, 255)).save(root / name)
                    rows.append(json.dumps({
                        "sample_id": f"{split}{i}", "dataset_id": "d", "dataset_version": "1",
                        "writer_id": f"w{split}{i}", "page_id": f"p{split}{i}",
                        "image_path": name, "text": "我a" if i == 0 else "a",
                        "bounding_box": {"x": 0, "y": 0, "w": 64, "h": 48},
                        "character_labels": ["我", "a"], "language": "mixed",
                        "script_type": "han_latin", "document_type": "doc",
                        "sample_type": "text_line", "license_id": "L", "split": split,
                        "source_reference": "r"}, ensure_ascii=False))
                (root / f"{split}.jsonl").write_text("\n".join(rows) + "\n", encoding="utf-8")
            ds = UnifiedLineDataset(root / "train.jsonl", charset, max_width=80)
            image, target, text = ds[0]
            self.assertEqual(tuple(image.shape), (3, 48, 64))
            self.assertEqual(target.tolist(), [1, 2])
            (root / "bad.jsonl").write_text(json.dumps({
                "sample_id": "b", "text": "龘", "image_path": "lines/train_0.png"}) + "\n",
                encoding="utf-8")
            with self.assertRaises(ValueError):
                UnifiedLineDataset(root / "bad.jsonl", charset)
            summary = run_training(TrainConfig(
                experiment="unified_smoke", arch="svtr", unified_manifest=str(root),
                charset_path=str(charset_path), train_split="train", val_splits=["val"],
                epochs=1, batch_size=2, num_threads=1, early_stopping_patience=0,
                out_dir=str(root / "runs"), seed=3, line_max_width=80))
            self.assertEqual(summary["num_classes"], 4)
            self.assertEqual(summary["arch"], "svtr")
            self.assertEqual(summary["charset_version"], "9.9")
            self.assertEqual(summary["epochs_run"], 1)

    def test_collate_pads_with_paper_background(self):
        from training.datasets.torch_dataset import collate
        import torch
        img1 = torch.full((3, 48, 100), 1.0)
        img2 = torch.full((3, 48, 200), 1.0)
        padded, flat, lengths, texts = collate([(img1, torch.tensor([1]), "a"),
                                                (img2, torch.tensor([1]), "b")])
        self.assertEqual(tuple(padded.shape), (2, 3, 48, 200))
        self.assertTrue(bool((padded == 1.0).all()))


if __name__ == "__main__":
    unittest.main()
