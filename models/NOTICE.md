# AlphaFocus offline detection weights

For private testing only. Do not redistribute the APK, models or Sony SDK.

- Ultralytics YOLO11n (COCO) and YOLOv8n Open Images V7, © Ultralytics,
  AGPL-3.0 or separately licensed: https://www.ultralytics.com/license
  https://github.com/ultralytics/assets/releases/tag/v8.3.0
- Microsoft MegaDetector V6 YOLOv10 Compact, © Microsoft and contributors,
  AGPL-3.0 per https://github.com/microsoft/MegaDetector/blob/main/docs/model_zoo.md
  https://zenodo.org/records/15398270
- Detection labels adapted from Ultralytics COCO / Open Images V7 configurations.
  Open Images annotations © Google LLC, CC BY 4.0:
  https://storage.googleapis.com/openimages/web/factsfigures_v7.html#licenses
  https://creativecommons.org/licenses/by/4.0/

The two alternative weights were converted to fixed 416×416 ncnn graphs with
Ultralytics and pnnx (see setup/convert-models.py), without fine-tuning.
GNU AGPL v3: https://www.gnu.org/licenses/agpl-3.0.html
