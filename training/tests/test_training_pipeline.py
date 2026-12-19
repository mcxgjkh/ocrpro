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
from training.train.ctc_trainer import (TrainConfig, build_index_to_char,  # noqa: E402
                                        edit_distance, evaluate, greedy_decode)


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


if __name__ == "__main__":
    unittest.main()
