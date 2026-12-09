"""Writes Design/AreaEditor.dwocanvas.json: the training-area editor screen for DwoCanvas.

    python -I Tools/ui/make_area_editor_design.py
    __dwookit.bat canvas-validate Design/AreaEditor.dwocanvas.json
    __dwookit.bat canvas-import  Design/AreaEditor.dwocanvas.json

Three Widget Blueprints come out under /Game/UI/AreaEditor, each with a C++ parent that holds the behaviour
(Source/GeoSync50/Public/GeoAreaEditorWidgets.h). Every node a parent binds has `widgetName` equal to the
BindWidget field name, so DwoCanvas checks the binding when it imports.

Only solid fills, inside strokes and corner radius are used, so every widget is a standard UMG widget and the
game does not need the DwoCanvas runtime module.

Sizes are design pixels on a 1920 x 1080 screen; DwoCanvas scales font sizes by 0.75.
"""

import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "Design", "AreaEditor.dwocanvas.json")
W, H = 1920, 1080

PANEL = [0.055, 0.065, 0.085, 0.94]
FIELD = [1, 1, 1, 0.05]
LINE = [1, 1, 1, 0.08]
TEXT = [0.93, 0.95, 0.98, 1]
MUTED = [0.62, 0.66, 0.73, 1]
ACCENT = [0.20, 0.48, 0.95, 1]
GREEN = [0.14, 0.42, 0.22, 1]
RED = [0.70, 0.20, 0.20, 1]
ERROR = [1.0, 0.45, 0.42, 1]

_used = {}


def nid(prefix, name):
    """Stable ids from the layer name, so adding a layer does not renumber the others (reimport keys on ids)."""
    base = f"{prefix}:{name}"
    _used[base] = _used.get(base, 0) + 1
    return base if _used[base] == 1 else f"{base}#{_used[base]}"


def text(name, content, size=18, weight=400, color=TEXT, w=200, h=None, bind=None, align=None, wrap=False):
    node = {
        "id": nid("T", name), "name": name, "type": "text",
        "box": {"x": 0, "y": 0, "w": w, "h": h or round(size * 1.4)},
        "text": {
            "content": content,
            "font": {"family": "Roboto", "weight": weight, "size": size},
            "color": color,
            "autoResize": "height" if wrap else "width",
        },
    }
    if align:
        node["text"]["align"] = align
    if bind:
        node["widgetName"] = bind
        node["variable"] = True
    return node


def frame(name, w, h, children=(), layout=None, fills=None, radius=None, stroke=None, bind=None, role=None,
          sizing=None, constraints=None, x=0, y=0, visible=None, clip=None):
    node = {"id": nid("F", name), "name": name, "type": "frame", "box": {"x": x, "y": y, "w": w, "h": h}}
    if role:
        node["role"] = role
    if layout:
        node["layout"] = layout
    if sizing:
        node["sizing"] = sizing
    if constraints:
        node["constraints"] = constraints
    if fills:
        node["fills"] = [{"type": "solid", "color": fills}]
    if radius is not None:
        node["radius"] = [radius] * 4
    if stroke:
        node["stroke"] = {"color": stroke, "width": 1, "align": "inside"}
    if visible is not None:
        node["visible"] = visible
    if clip is not None:
        node["clip"] = clip
    if bind:
        node["widgetName"] = bind
        node["variable"] = True
    node["children"] = list(children)
    return node


def button(bind, label, w, h=44, fill=ACCENT, label_bind=None, size=17, weight=700, sizing=None):
    hovered = [min(1, c * 1.25) for c in fill[:3]] + [fill[3]]
    pressed = [c * 0.8 for c in fill[:3]] + [fill[3]]
    node = frame(bind, w, h, [text(label_bind or (bind + "Label"), label, size, weight, w=w - 24, bind=label_bind, align="center")],
                 layout={"mode": "horizontal", "padding": [12, 0, 12, 0], "mainAlign": "center", "crossAlign": "center"},
                 fills=fill, radius=8, bind=bind, role="button", sizing=sizing or {"h": "fixed", "v": "fixed"})
    node["states"] = {
        "hovered": {"fills": [{"type": "solid", "color": hovered}]},
        "pressed": {"fills": [{"type": "solid", "color": pressed}]},
        "disabled": {"fills": [{"type": "solid", "color": [0.25, 0.27, 0.30, 0.8]}]},
    }
    return node


def field(key, label, value_node):
    return frame("Field" + key, 380, 54, [text("Label" + key, label, 14, 400, MUTED, w=380), value_node],
                 layout={"mode": "vertical", "gap": 2}, sizing={"h": "fill", "v": "hug"})


def editor_screen():
    # Left: the list, fixed.
    list_panel = frame(
        "ListPanel", 360, H,
        [
            text("Title", "훈련지역", 28, 700, w=320),
            text("ListStatusText", "불러오는 중…", 15, 400, MUTED, w=320, bind="ListStatusText"),
            frame("AreaList", 320, 700, [], layout={"mode": "vertical", "gap": 4}, role="scroll", bind="AreaList",
                  sizing={"h": "fill", "v": "fill"}),
            button("RefreshButton", "다시 시도", 320, fill=[0.25, 0.28, 0.34, 1], sizing={"h": "fill", "v": "fixed"}),
            button("CreateButton", "+ 훈련지역 생성", 320, 52, sizing={"h": "fill", "v": "fixed"}),
            button("BackButton", "로비로", 320, fill=[0.22, 0.24, 0.29, 1], sizing={"h": "fill", "v": "fixed"}),
        ],
        layout={"mode": "vertical", "gap": 12, "padding": [20, 24, 20, 24]},
        fills=PANEL, bind="ListPanel", constraints={"h": "min", "v": "stretch"},
    )

    name_input = frame("NameInput", 380, 44, [text("NameInputText", "", 18, 400, w=360)],
                       fills=FIELD, radius=6, stroke=LINE, role="textInput", bind="NameInput",
                       sizing={"h": "fill", "v": "fixed"})
    detail = frame(
        "DetailPanel", 420, H,
        [
            frame("DetailHeader", 380, 40, [
                text("DetailTitle", "훈련지역 정보", 24, 700, w=300),
                frame("HeaderGap", 10, 10, role="spacer", sizing={"h": "fill", "v": "fixed"}),
                button("CloseDetailButton", "✕", 40, 36, fill=[0.2, 0.22, 0.27, 1]),
            ], layout={"mode": "horizontal", "crossAlign": "center"}, sizing={"h": "fill", "v": "hug"}),
            field("Name", "이름", name_input),
            text("NameErrorText", "", 14, 400, ERROR, w=380, bind="NameErrorText", wrap=True),
            field("Author", "작성자", text("AuthorText", "—", 18, 400, w=380, bind="AuthorText")),
            field("Created", "작성일", text("CreatedText", "—", 18, 400, w=380, bind="CreatedText")),
            field("Mgrs", "MGRS", text("MgrsText", "—", 18, 700, w=380, bind="MgrsText")),
            frame("LatLon", 380, 54, [
                field("Lat", "위도", text("LatText", "—", 18, 400, w=180, bind="LatText")),
                field("Lon", "경도", text("LonText", "—", 18, 400, w=180, bind="LonText")),
            ], layout={"mode": "horizontal", "gap": 16}, sizing={"h": "fill", "v": "hug"}),
            text("DetailNoticeText", "", 14, 400, MUTED, w=380, bind="DetailNoticeText", wrap=True),
            frame("DetailGap", 10, 10, role="spacer", sizing={"h": "fixed", "v": "fill"}),
            button("DragToggleButton", "사각 드래그", 380, 44, fill=GREEN, label_bind="DragToggleText",
                   sizing={"h": "fill", "v": "fixed"}),
            frame("DetailButtons", 380, 52, [
                button("DeleteButton", "삭제", 120, 52, fill=RED),
                button("PrimaryButton", "생성하기", 244, 52, label_bind="PrimaryButtonText", sizing={"h": "fill", "v": "fixed"}),
            ], layout={"mode": "horizontal", "gap": 16}, sizing={"h": "fill", "v": "hug"}),
        ],
        layout={"mode": "vertical", "gap": 12, "padding": [20, 24, 20, 24]},
        fills=PANEL, bind="DetailPanel", x=W - 420, constraints={"h": "max", "v": "stretch"},
    )

    toast = frame("ToastBox", 560, 52, [text("ToastText", "", 17, 400, w=520, bind="ToastText", align="center")],
                  layout={"mode": "horizontal", "padding": [20, 12, 20, 12], "mainAlign": "center", "crossAlign": "center"},
                  fills=[0.08, 0.09, 0.12, 0.92], radius=10, bind="ToastBox",
                  x=(W - 560) // 2, y=32, constraints={"h": "center", "v": "min"}, sizing={"h": "hug", "v": "hug"})

    cursor = text("CursorText", "", 15, 400, [1, 1, 1, 0.85], w=700, bind="CursorText", align="center")
    cursor["box"].update({"x": (W - 700) // 2, "y": H - 44})
    cursor["constraints"] = {"h": "center", "v": "max"}

    dialog = frame("ConfirmDialog", 520, 200, [
        text("ConfirmText", "삭제할까요?", 19, 400, w=472, bind="ConfirmText", wrap=True),
        frame("ConfirmGap", 10, 10, role="spacer", sizing={"h": "fixed", "v": "fill"}),
        frame("ConfirmButtons", 472, 48, [
            frame("ConfirmButtonsGap", 10, 10, role="spacer", sizing={"h": "fill", "v": "fixed"}),
            button("ConfirmNoButton", "취소", 120, 48, fill=[0.25, 0.28, 0.34, 1]),
            button("ConfirmYesButton", "삭제", 140, 48, fill=RED, label_bind="ConfirmYesText"),
        ], layout={"mode": "horizontal", "gap": 12}, sizing={"h": "fill", "v": "hug"}),
    ], layout={"mode": "vertical", "gap": 16, "padding": [24, 24, 24, 24]}, fills=[0.10, 0.11, 0.15, 1], radius=12,
        x=(W - 520) // 2, y=(H - 200) // 2, constraints={"h": "center", "v": "center"})
    confirm = frame("ConfirmBox", W, H, [dialog], fills=[0, 0, 0, 0.55], bind="ConfirmBox",
                    constraints={"h": "stretch", "v": "stretch"})

    # An empty frame becomes an Image; one hidden child makes it a CanvasPanel the markers are added to.
    markers = frame("MarkerLayer", W, H, [frame("MarkerSeed", 1, 1, [], visible=False)], bind="MarkerLayer",
                    constraints={"h": "stretch", "v": "stretch"})
    drag = frame("DragRect", 220, 160, [], fills=[0.2, 0.9, 0.35, 0.12], stroke=[0.2, 0.9, 0.35, 1], bind="DragRect",
                 x=850, y=460)

    # Children of a frame without auto layout are drawn in order: globe overlays first, dialogs last.
    root = frame("AreaEditor", W, H, [markers, drag, list_panel, detail, toast, cursor, confirm])
    return {"id": "D:editor", "name": "AreaEditor", "kind": "screen",
            "target": "/Game/UI/AreaEditor/WBP_AreaEditor", "parentClass": "/Script/GeoSync50.GeoAreaEditorWidget",
            "root": root}


def list_item():
    row = frame("ItemButton", 320, 52, [
        text("ItemName", "새 훈련지역 1", 17, 400, w=200, bind="ItemName"),
        frame("ItemGap", 10, 10, role="spacer", sizing={"h": "fill", "v": "fixed"}),
        text("ItemState", "저장 안 됨", 13, 400, [1.0, 0.78, 0.35, 1], w=80, bind="ItemState"),
    ], layout={"mode": "horizontal", "padding": [14, 0, 14, 0], "crossAlign": "center"},
        fills=[0.10, 0.12, 0.16, 1], radius=6, role="button", bind="ItemButton", sizing={"h": "fill", "v": "fixed"})
    row["states"] = {"hovered": {"fills": [{"type": "solid", "color": [0.16, 0.19, 0.25, 1]}]},
                     "pressed": {"fills": [{"type": "solid", "color": [0.08, 0.10, 0.13, 1]}]}}
    root = frame("AreaListItem", 320, 52, [row], layout={"mode": "vertical"})
    return {"id": "D:item", "name": "AreaListItem", "kind": "screen",
            "target": "/Game/UI/AreaEditor/WBP_AreaListItem", "parentClass": "/Script/GeoSync50.GeoAreaListItemWidget",
            "root": root}


def marker():
    bubble = frame("MarkerButton", 180, 36, [
        frame("MarkerIcon", 14, 14, [], fills=[0.18, 0.55, 0.95, 1], radius=7, bind="MarkerIcon"),
        text("MarkerName", "훈련지역", 15, 700, w=140, bind="MarkerName"),
    ], layout={"mode": "horizontal", "gap": 8, "padding": [10, 6, 12, 6], "crossAlign": "center"},
        fills=[0.05, 0.06, 0.08, 0.85], radius=18, role="button", bind="MarkerButton",
        sizing={"h": "hug", "v": "hug"})
    bubble["states"] = {"hovered": {"fills": [{"type": "solid", "color": [0.12, 0.14, 0.18, 0.95]}]}}
    # The tip under the bubble marks the exact point (the widget is placed with its bottom centre on it).
    tip = frame("MarkerTip", 4, 14, [], fills=[1, 1, 1, 0.9], radius=2)
    root = frame("AreaMarker", 180, 50, [bubble, tip], layout={"mode": "vertical", "crossAlign": "center"})
    return {"id": "D:marker", "name": "AreaMarker", "kind": "screen",
            "target": "/Game/UI/AreaEditor/WBP_AreaMarker", "parentClass": "/Script/GeoSync50.GeoAreaMarkerWidget",
            "root": root}


def main():
    doc = {
        "schema": "dwocanvas/2",
        "source": {"tool": "hand", "adapter": "geosync50-area-editor/1", "mode": "extract",
                   "file": "AreaEditor", "x-generator": "Tools/ui/make_area_editor_design.py"},
        "capabilities": ["layout.flow", "layout.constraints", "stable-ids"],
        "documents": [editor_screen(), list_item(), marker()],
    }
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        json.dump(doc, f, ensure_ascii=False, indent=1)
        f.write("\n")
    print(os.path.normpath(OUT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
