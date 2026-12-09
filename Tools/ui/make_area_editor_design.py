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
sys.path.insert(0, os.path.join(HERE, ".."))  # `python -I` leaves the script's folder off the path
import geosync_paths as gp  # noqa: E402

OUT = os.path.join(HERE, "..", "..", *gp.AREA_EDITOR_DESIGN_PARTS)

# ---------------------------------------------------------------- the document

SCHEMA = "dwocanvas/2"
SOURCE = {"tool": "hand", "adapter": "geosync50-area-editor/1", "mode": "extract",
          "file": "AreaEditor", "x-generator": "Tools/ui/make_area_editor_design.py"}
CAPABILITIES = ["layout.flow", "layout.constraints", "stable-ids"]
JSON_INDENT = 1
ASSET_FOLDER = "/Game/UI/AreaEditor"      # where the Widget Blueprints go
PARENT_MODULE = "/Script/GeoSync50"       # their C++ parents (GeoAreaEditorWidgets.h)

# ---------------------------------------------------------------- design tokens

W, H = 1920, 1080

# Colours, RGBA 0..1
PANEL = [0.055, 0.065, 0.085, 0.94]
FIELD = [1, 1, 1, 0.05]
LINE = [1, 1, 1, 0.08]
TEXT = [0.93, 0.95, 0.98, 1]
MUTED = [0.62, 0.66, 0.73, 1]
ACCENT = [0.20, 0.48, 0.95, 1]
GREEN = [0.14, 0.42, 0.22, 1]
RED = [0.70, 0.20, 0.20, 1]
ERROR = [1.0, 0.45, 0.42, 1]
BUTTON_GREY = [0.25, 0.28, 0.34, 1]       # secondary buttons
BUTTON_DARK = [0.22, 0.24, 0.29, 1]
BUTTON_CLOSE = [0.2, 0.22, 0.27, 1]
BUTTON_DISABLED = [0.25, 0.27, 0.30, 0.8]
TOAST_FILL = [0.08, 0.09, 0.12, 0.92]
CURSOR_TEXT = [1, 1, 1, 0.85]
DIALOG_FILL = [0.10, 0.11, 0.15, 1]
SCRIM = [0, 0, 0, 0.55]                   # behind the confirm dialog
DRAG_FILL = [0.2, 0.9, 0.35, 0.12]
DRAG_LINE = [0.2, 0.9, 0.35, 1]
ITEM_FILL = [0.10, 0.12, 0.16, 1]
ITEM_HOVERED = [0.16, 0.19, 0.25, 1]
ITEM_PRESSED = [0.08, 0.10, 0.13, 1]
ITEM_UNSAVED = [1.0, 0.78, 0.35, 1]
MARKER_ICON = [0.18, 0.55, 0.95, 1]
MARKER_FILL = [0.05, 0.06, 0.08, 0.85]
MARKER_HOVERED = [0.12, 0.14, 0.18, 0.95]
MARKER_TIP = [1, 1, 1, 0.9]
HOVER_GAIN = 1.25      # a button's hovered and pressed fills come from its own fill
PRESS_GAIN = 0.8

# Type
FONT = "Roboto"
REGULAR, BOLD = 400, 700
LINE_HEIGHT = 1.4
SIZE_TITLE = 28
SIZE_HEADING = 24
SIZE_DIALOG = 19
SIZE_BODY = 18
SIZE_BUTTON = 17
SIZE_SMALL = 15
SIZE_LABEL = 14
SIZE_CAPTION = 13

# Panels: the list on the left, the detail on the right, both as tall as the screen
PAD_X, PAD_Y = 20, 24
PANEL_PADDING = [PAD_X, PAD_Y, PAD_X, PAD_Y]
PANEL_GAP = 12
LIST_W = 360
LIST_INNER_W = LIST_W - 2 * PAD_X
DETAIL_W = 420
DETAIL_INNER_W = DETAIL_W - 2 * PAD_X
LIST_H = 700            # the scroll box in the design; it fills the panel at run time

# Controls
BUTTON_H = 44
BUTTON_TALL_H = 52
BUTTON_PAD_X = 12
BUTTON_RADIUS = 8
FIELD_H = 54            # a label over a value
FIELD_GAP = 2
INPUT_H = 44
INPUT_RADIUS = 6
INPUT_TEXT_INSET = 20
ROW_GAP = 16
SPACER = 10             # a spacer's own size does not matter: it fills
HEADER_H = 40
CLOSE_W, CLOSE_H = 40, 36
DELETE_W = 120
HALF_FIELD_W = 180      # latitude and longitude side by side

# Overlays
TOAST_W, TOAST_H, TOAST_Y, TOAST_RADIUS = 560, 52, 32, 10
TOAST_PADDING = [20, 12, 20, 12]
CURSOR_W, CURSOR_BOTTOM = 700, 44
DIALOG_W, DIALOG_H, DIALOG_PAD, DIALOG_RADIUS, DIALOG_GAP = 520, 200, 24, 12, 16
DIALOG_INNER_W = DIALOG_W - 2 * DIALOG_PAD
DIALOG_BUTTON_H = 48
DIALOG_NO_W, DIALOG_YES_W = 120, 140
DIALOG_BUTTON_GAP = 12
DRAG_RECT = {"x": 850, "y": 460, "w": 220, "h": 160}   # where the drag rectangle sits in the design only

# List item
ITEM_H = 52
ITEM_PADDING = [14, 0, 14, 0]
ITEM_RADIUS = 6
ITEM_NAME_W, ITEM_STATE_W = 200, 80

# Map marker: a bubble with a tip under it
MARKER_W, MARKER_H = 180, 50
MARKER_BUBBLE_H, MARKER_BUBBLE_RADIUS = 36, 18
MARKER_PADDING = [10, 6, 12, 6]
MARKER_GAP = 8
MARKER_ICON_SIZE, MARKER_ICON_RADIUS = 14, 7
MARKER_NAME_W = 140
MARKER_TIP_W, MARKER_TIP_H, MARKER_TIP_RADIUS = 4, 14, 2

FILL_FIXED = {"h": "fill", "v": "fixed"}
FILL_HUG = {"h": "fill", "v": "hug"}
FIXED_FILL = {"h": "fixed", "v": "fill"}
FIXED_FIXED = {"h": "fixed", "v": "fixed"}
HUG_HUG = {"h": "hug", "v": "hug"}

# ---------------------------------------------------------------- node builders

_used = {}


def nid(prefix, name):
    """Stable ids from the layer name, so adding a layer does not renumber the others (reimport keys on ids)."""
    base = f"{prefix}:{name}"
    _used[base] = _used.get(base, 0) + 1
    return base if _used[base] == 1 else f"{base}#{_used[base]}"


def solid(color):
    return [{"type": "solid", "color": color}]


def text(name, content, size=SIZE_BODY, weight=REGULAR, color=TEXT, w=200, h=None, bind=None, align=None, wrap=False):
    node = {
        "id": nid("T", name), "name": name, "type": "text",
        "box": {"x": 0, "y": 0, "w": w, "h": h or round(size * LINE_HEIGHT)},
        "text": {
            "content": content,
            "font": {"family": FONT, "weight": weight, "size": size},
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
        node["fills"] = solid(fills)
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


def spacer(name, sizing):
    return frame(name, SPACER, SPACER, role="spacer", sizing=sizing)


def button(bind, label, w, h=BUTTON_H, fill=ACCENT, label_bind=None, size=SIZE_BUTTON, weight=BOLD, sizing=None):
    hovered = [min(1, c * HOVER_GAIN) for c in fill[:3]] + [fill[3]]
    pressed = [c * PRESS_GAIN for c in fill[:3]] + [fill[3]]
    label_node = text(label_bind or (bind + "Label"), label, size, weight, w=w - 2 * BUTTON_PAD_X, bind=label_bind,
                      align="center")
    node = frame(bind, w, h, [label_node],
                 layout={"mode": "horizontal", "padding": [BUTTON_PAD_X, 0, BUTTON_PAD_X, 0], "mainAlign": "center",
                         "crossAlign": "center"},
                 fills=fill, radius=BUTTON_RADIUS, bind=bind, role="button", sizing=sizing or dict(FIXED_FIXED))
    node["states"] = {
        "hovered": {"fills": solid(hovered)},
        "pressed": {"fills": solid(pressed)},
        "disabled": {"fills": solid(BUTTON_DISABLED)},
    }
    return node


def field(key, label, value_node):
    return frame("Field" + key, DETAIL_INNER_W, FIELD_H,
                 [text("Label" + key, label, SIZE_LABEL, REGULAR, MUTED, w=DETAIL_INNER_W), value_node],
                 layout={"mode": "vertical", "gap": FIELD_GAP}, sizing=dict(FILL_HUG))


def value(bind, w=DETAIL_INNER_W, weight=REGULAR):
    """A value the C++ parent fills in; a dash until then."""
    return text(bind, "—", SIZE_BODY, weight, w=w, bind=bind)


# ---------------------------------------------------------------- the three screens

def list_panel():
    """Left: the list, fixed."""
    return frame(
        "ListPanel", LIST_W, H,
        [
            text("Title", "훈련지역", SIZE_TITLE, BOLD, w=LIST_INNER_W),
            text("ListStatusText", "불러오는 중…", SIZE_SMALL, REGULAR, MUTED, w=LIST_INNER_W, bind="ListStatusText"),
            frame("AreaList", LIST_INNER_W, LIST_H, [], layout={"mode": "vertical", "gap": 4}, role="scroll",
                  bind="AreaList", sizing={"h": "fill", "v": "fill"}),
            button("RefreshButton", "다시 시도", LIST_INNER_W, fill=BUTTON_GREY, sizing=dict(FILL_FIXED)),
            button("CreateButton", "+ 훈련지역 생성", LIST_INNER_W, BUTTON_TALL_H, sizing=dict(FILL_FIXED)),
            button("BackButton", "로비로", LIST_INNER_W, fill=BUTTON_DARK, sizing=dict(FILL_FIXED)),
        ],
        layout={"mode": "vertical", "gap": PANEL_GAP, "padding": list(PANEL_PADDING)},
        fills=PANEL, bind="ListPanel", constraints={"h": "min", "v": "stretch"},
    )


def detail_panel():
    name_input = frame("NameInput", DETAIL_INNER_W, INPUT_H,
                       [text("NameInputText", "", SIZE_BODY, REGULAR, w=DETAIL_INNER_W - INPUT_TEXT_INSET)],
                       fills=FIELD, radius=INPUT_RADIUS, stroke=LINE, role="textInput", bind="NameInput",
                       sizing=dict(FILL_FIXED))
    return frame(
        "DetailPanel", DETAIL_W, H,
        [
            frame("DetailHeader", DETAIL_INNER_W, HEADER_H, [
                text("DetailTitle", "훈련지역 정보", SIZE_HEADING, BOLD, w=300),
                spacer("HeaderGap", dict(FILL_FIXED)),
                button("CloseDetailButton", "✕", CLOSE_W, CLOSE_H, fill=BUTTON_CLOSE),
            ], layout={"mode": "horizontal", "crossAlign": "center"}, sizing=dict(FILL_HUG)),
            field("Name", "이름", name_input),
            text("NameErrorText", "", SIZE_LABEL, REGULAR, ERROR, w=DETAIL_INNER_W, bind="NameErrorText", wrap=True),
            field("Author", "작성자", value("AuthorText")),
            field("Created", "작성일", value("CreatedText")),
            field("Mgrs", "MGRS", value("MgrsText", weight=BOLD)),
            frame("LatLon", DETAIL_INNER_W, FIELD_H, [
                field("Lat", "위도", value("LatText", HALF_FIELD_W)),
                field("Lon", "경도", value("LonText", HALF_FIELD_W)),
            ], layout={"mode": "horizontal", "gap": ROW_GAP}, sizing=dict(FILL_HUG)),
            text("DetailNoticeText", "", SIZE_LABEL, REGULAR, MUTED, w=DETAIL_INNER_W, bind="DetailNoticeText", wrap=True),
            spacer("DetailGap", dict(FIXED_FILL)),
            button("DragToggleButton", "사각 드래그", DETAIL_INNER_W, BUTTON_H, fill=GREEN, label_bind="DragToggleText",
                   sizing=dict(FILL_FIXED)),
            frame("DetailButtons", DETAIL_INNER_W, BUTTON_TALL_H, [
                button("DeleteButton", "삭제", DELETE_W, BUTTON_TALL_H, fill=RED),
                button("PrimaryButton", "생성하기", DETAIL_INNER_W - DELETE_W - ROW_GAP, BUTTON_TALL_H,
                       label_bind="PrimaryButtonText", sizing=dict(FILL_FIXED)),
            ], layout={"mode": "horizontal", "gap": ROW_GAP}, sizing=dict(FILL_HUG)),
        ],
        layout={"mode": "vertical", "gap": PANEL_GAP, "padding": list(PANEL_PADDING)},
        fills=PANEL, bind="DetailPanel", x=W - DETAIL_W, constraints={"h": "max", "v": "stretch"},
    )


def toast():
    inner_w = TOAST_W - TOAST_PADDING[0] - TOAST_PADDING[2]
    return frame("ToastBox", TOAST_W, TOAST_H,
                 [text("ToastText", "", SIZE_BUTTON, REGULAR, w=inner_w, bind="ToastText", align="center")],
                 layout={"mode": "horizontal", "padding": list(TOAST_PADDING), "mainAlign": "center", "crossAlign": "center"},
                 fills=TOAST_FILL, radius=TOAST_RADIUS, bind="ToastBox",
                 x=(W - TOAST_W) // 2, y=TOAST_Y, constraints={"h": "center", "v": "min"}, sizing=dict(HUG_HUG))


def cursor_readout():
    node = text("CursorText", "", SIZE_SMALL, REGULAR, CURSOR_TEXT, w=CURSOR_W, bind="CursorText", align="center")
    node["box"].update({"x": (W - CURSOR_W) // 2, "y": H - CURSOR_BOTTOM})
    node["constraints"] = {"h": "center", "v": "max"}
    return node


def confirm_box():
    dialog = frame("ConfirmDialog", DIALOG_W, DIALOG_H, [
        text("ConfirmText", "삭제할까요?", SIZE_DIALOG, REGULAR, w=DIALOG_INNER_W, bind="ConfirmText", wrap=True),
        spacer("ConfirmGap", dict(FIXED_FILL)),
        frame("ConfirmButtons", DIALOG_INNER_W, DIALOG_BUTTON_H, [
            spacer("ConfirmButtonsGap", dict(FILL_FIXED)),
            button("ConfirmNoButton", "취소", DIALOG_NO_W, DIALOG_BUTTON_H, fill=BUTTON_GREY),
            button("ConfirmYesButton", "삭제", DIALOG_YES_W, DIALOG_BUTTON_H, fill=RED, label_bind="ConfirmYesText"),
        ], layout={"mode": "horizontal", "gap": DIALOG_BUTTON_GAP}, sizing=dict(FILL_HUG)),
    ], layout={"mode": "vertical", "gap": DIALOG_GAP, "padding": [DIALOG_PAD] * 4}, fills=DIALOG_FILL, radius=DIALOG_RADIUS,
        x=(W - DIALOG_W) // 2, y=(H - DIALOG_H) // 2, constraints={"h": "center", "v": "center"})
    return frame("ConfirmBox", W, H, [dialog], fills=SCRIM, bind="ConfirmBox",
                 constraints={"h": "stretch", "v": "stretch"})


def editor_root():
    # An empty frame becomes an Image; one hidden child makes it a CanvasPanel the markers are added to.
    markers = frame("MarkerLayer", W, H, [frame("MarkerSeed", 1, 1, [], visible=False)], bind="MarkerLayer",
                    constraints={"h": "stretch", "v": "stretch"})
    drag = frame("DragRect", DRAG_RECT["w"], DRAG_RECT["h"], [], fills=DRAG_FILL, stroke=DRAG_LINE, bind="DragRect",
                 x=DRAG_RECT["x"], y=DRAG_RECT["y"])
    # Children of a frame without auto layout are drawn in order: globe overlays first, dialogs last.
    return frame("AreaEditor", W, H,
                 [markers, drag, list_panel(), detail_panel(), toast(), cursor_readout(), confirm_box()])


def list_item_root():
    row = frame("ItemButton", LIST_INNER_W, ITEM_H, [
        text("ItemName", "새 훈련지역 1", SIZE_BUTTON, REGULAR, w=ITEM_NAME_W, bind="ItemName"),
        spacer("ItemGap", dict(FILL_FIXED)),
        text("ItemState", "저장 안 됨", SIZE_CAPTION, REGULAR, ITEM_UNSAVED, w=ITEM_STATE_W, bind="ItemState"),
    ], layout={"mode": "horizontal", "padding": list(ITEM_PADDING), "crossAlign": "center"},
        fills=ITEM_FILL, radius=ITEM_RADIUS, role="button", bind="ItemButton", sizing=dict(FILL_FIXED))
    row["states"] = {"hovered": {"fills": solid(ITEM_HOVERED)},
                     "pressed": {"fills": solid(ITEM_PRESSED)}}
    return frame("AreaListItem", LIST_INNER_W, ITEM_H, [row], layout={"mode": "vertical"})


def marker_root():
    bubble = frame("MarkerButton", MARKER_W, MARKER_BUBBLE_H, [
        frame("MarkerIcon", MARKER_ICON_SIZE, MARKER_ICON_SIZE, [], fills=MARKER_ICON, radius=MARKER_ICON_RADIUS,
              bind="MarkerIcon"),
        text("MarkerName", "훈련지역", SIZE_SMALL, BOLD, w=MARKER_NAME_W, bind="MarkerName"),
    ], layout={"mode": "horizontal", "gap": MARKER_GAP, "padding": list(MARKER_PADDING), "crossAlign": "center"},
        fills=MARKER_FILL, radius=MARKER_BUBBLE_RADIUS, role="button", bind="MarkerButton",
        sizing=dict(HUG_HUG))
    bubble["states"] = {"hovered": {"fills": solid(MARKER_HOVERED)}}
    # The tip under the bubble marks the exact point (the widget is placed with its bottom centre on it).
    tip = frame("MarkerTip", MARKER_TIP_W, MARKER_TIP_H, [], fills=MARKER_TIP, radius=MARKER_TIP_RADIUS)
    return frame("AreaMarker", MARKER_W, MARKER_H, [bubble, tip], layout={"mode": "vertical", "crossAlign": "center"})


# (document id, name, Widget Blueprint, C++ parent class, what builds the root), in the order they are written
SCREENS = (
    ("D:editor", "AreaEditor", "WBP_AreaEditor", "GeoAreaEditorWidget", editor_root),
    ("D:item", "AreaListItem", "WBP_AreaListItem", "GeoAreaListItemWidget", list_item_root),
    ("D:marker", "AreaMarker", "WBP_AreaMarker", "GeoAreaMarkerWidget", marker_root),
)


def screen(doc_id, name, blueprint, parent, build_root):
    return {"id": doc_id, "name": name, "kind": "screen",
            "target": f"{ASSET_FOLDER}/{blueprint}", "parentClass": f"{PARENT_MODULE}.{parent}",
            "root": build_root()}


def document():
    """The whole .dwocanvas.json as a dict."""
    _used.clear()
    return {
        "schema": SCHEMA,
        "source": dict(SOURCE),
        "capabilities": list(CAPABILITIES),
        "documents": [screen(*row) for row in SCREENS],
    }


def render(doc):
    return json.dumps(doc, ensure_ascii=False, indent=JSON_INDENT) + "\n"


def write(path, text_):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text_)


def main():
    write(OUT, render(document()))
    print(os.path.normpath(OUT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
