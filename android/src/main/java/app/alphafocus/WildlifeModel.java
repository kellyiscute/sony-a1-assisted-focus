package app.alphafocus;

enum WildlifeModel {
    YOLO11("yolo11", "YOLO11n", "默认 · 鸟、猫、狗、马、羊、牛、象、熊、斑马、长颈鹿"),
    OPEN_IMAGES("oiv7", "YOLOv8n · OIV7", "含猎豹、花豹、狮子、羚羊等 109 个动物标签，可能较慢"),
    MEGA_DETECTOR("mdv6", "MegaDetector V6 · Compact", "通用动物框 · 不区分物种，排除人和车辆标签"),
    YOLO11S("yolo11s", "YOLO11s · 建议配合 GPU", "同 YOLO11n 的 10 类动物，远处小目标检出更多 · CPU 下较慢");

    final String id, title, detail;

    WildlifeModel(String id, String title, String detail) {
        this.id = id;
        this.title = title;
        this.detail = detail;
    }

    static WildlifeModel find(String id) {
        for (WildlifeModel model : values()) if (model.id.equals(id)) return model;
        return null;
    }
}
