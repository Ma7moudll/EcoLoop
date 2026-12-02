# Waste classifier — model evaluation report

Trained artifact for the real inference path (`AI_SERVICE_CLASSIFIER=real`, `RealInferenceClassifier`, ONNX).

## Dataset

- **Source:** TrashNet (Gary Thung & Mindy Yang, Stanford) — https://github.com/garythung/trashnet
- **License:** CC BY 4.0 (authors' repository); fetched from the official Hugging Face mirror (`garythung/trashnet`, `dataset-resized.zip`, sha256 `c060e8abfe5d6de0578ca15be1ed8ad0794a865d333c3473d53d1d9ad6e38b8c`).
- **Images:** 2,527 (512×384 RGB).

Class mapping: plastic→plastic, metal→metal, paper→paper, glass+cardboard+trash→other.

### Class distribution (after mapping)

| class | count |
|---|---|
| plastic | 482 |
| metal | 410 |
| paper | 594 |
| other | 1041 |

Train/val split: stratified, val_ratio=0.2 (seed 42).

| split | samples | per class |
|---|---|---|
| train | 2022 | paper=475, plastic=386, metal=328, other=833 |
| val | 505 | paper=119, metal=82, other=208, plastic=96 |

## Model

- **Architecture:** MobileNetV3-Small (ImageNet-pretrained) + 2-layer head (1.08M params) transfer-learned on ImageNet.
- **Task head:** Linear(576,256) -> ReLU -> Dropout(0.2) -> Linear(256,4)
- **Export:** ONNX opset 13, batch=1, softmax output node, CPU (onnxruntime).
- **Artifact size:** 4.32 MB.

## Training

- epochs_head: 8
- epochs_finetune: 4
- batch_size: 32
- lr_head: 0.001
- lr_finetune: 0.0001
- val_ratio: 0.2
- seed: 42
- device: cpu

## Validation results (ONNX artifact, val set)

- **Accuracy:** 0.8713
- **Mean confidence:** 0.8652
- **Samples:** 505

| class | precision | recall | f1 | support |
|---|---|---|---|---|
| plastic | 0.876 | 0.812 | 0.843 | 96 |
| metal | 0.850 | 0.829 | 0.840 | 82 |
| paper | 0.889 | 0.941 | 0.914 | 119 |
| other | 0.867 | 0.875 | 0.871 | 208 |
| **macro avg** | | | **0.867** | |

```
Confusion matrix (val):
                plastic    metal    paper    other
plastic             78        3        4       11
metal                2       68        1       11
paper                1        0      112        6
other                8        9        9      182
```

Confusion matrix rendered in `confusion_matrix.png`.

## Inference latency (onnxruntime, CPU)

- mean **21.2 ms**, median **7.1 ms**, p95 **73.5 ms** (n=100, single 512×384 JPEG, M-series Mac).

## Limitations (read before claiming production-readiness)

- **Small, single-source dataset** (2,527 images, one camera setup). Real station-top captures will differ in lighting, angle and distance — expect distribution shift.
- **`other` is a heterogeneous dump** (glass + cardboard + trash): its precision/recall understates real-world open-set rejection.
- Confidence is the raw softmax probability, **not a calibrated** probability; the backend policy thresholds are the authority, not an ML guarantee.
- Background clutter (hands, bins, carriers) is not represented; the simulated scanner feed is idealised.
- The model was trained on a single stratified split, not cross-validated; numbers are on that held-out val set.
