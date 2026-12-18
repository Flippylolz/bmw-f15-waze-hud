"""Verify the offline My Vehicle entries independently of the generator."""
from pathlib import Path
import runpy
import sys
import tempfile
from unittest.mock import patch
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools/menu_descriptors.py"
MENU = Path("hmi/my-vehicle")
HEADER = Path("src/f15_vehicle_routes.h")
EXPECTED = (
    ("waze", 0, 105, 54, "Waze HUD", "Waze HUD"),
    ("map", 111, 100, 50, "bootmod3 maps", "Карты bootmod3"),
    ("flap", 111, 102, 51, "Exhaust flap", "Заслонка выхлопа"),
    ("sound", 111, 103, 52, "Active Sound", "Active Sound"),
    ("burble", 111, 104, 53, "Burble", "Прострелы"),
    ("codes", 102, 101, 80, "Engine codes", "Ошибки двигателя"),
)
BUTTONS = {"23": ("Read engine codes", "Считать коды"),
           "29": ("Next page", "Следующая страница"), "41": ("Refresh", "Обновить")}


def verify_layout(components):
    seen = set()
    boxes = []
    for element in components:
        assert element.tag in {"button", "label"}
        assert element.attrib["id"] not in seen
        seen.add(element.attrib["id"])
        props = {p.attrib["id"]: int(p.attrib["value"]) for p in element.findall("properties/property")}
        x, y, w, h = (props[k] for k in ("20", "21", "9", "10"))
        assert 0 <= x < x + w <= 1280 and 0 <= y < y + h <= 480
        for left, top, right, bottom in boxes:
            assert x + w <= left or y + h <= top or x >= right or y >= bottom
        boxes.append((x, y, x + w, y + h))


def verify_entry(path, title, weight, state, model, locale):
    xml = ET.parse(path).getroot()
    assert xml.tag == "pluginApps"
    app, = xml
    assert app.tag == "pluginApp"
    assert app.attrib == dict(applicationType="VehicleInformation", applicationWeight=str(weight), text=title)
    assert [item.tag for item in app] == ["entryButton", "actions", "models", "hmiStates"]
    assert app.find("entryButton").attrib == dict(id="1", action="10")
    assert app.find("entryButton/properties/property").attrib == dict(id="23", value="2")
    requested = {"waze": [], "codes": ["23", "29"]}.get(path.stem, ["41"])
    actions = [(item.tag, item.attrib) for item in app.find("actions")]
    assert actions == [("hmiAction", dict(id="10", target=str(state)))] + [
        ("raAction", dict(id=action)) for action in requested]
    screen, = app.find("hmiStates")
    assert screen.tag == "hmiState" and screen.attrib == dict(id=str(state), text=title)
    components, = screen
    assert components.tag == "components"
    verify_layout(components)
    buttons = [(b.get("action"), b.get("text")) for b in components.findall("button")]
    assert buttons == [(action, BUTTONS[action][locale]) for action in requested]
    models = [str(model)]
    if path.stem == "codes":
        models.extend("81 82 83 84 91 92 93 94".split())
    assert all(m.tag == "raDataModel" and m.get("modelType") == "Richtext" for m in app.find("models"))
    assert sorted(m.get("id") for m in app.find("models")) == models
    assert sorted(label.get("model") for label in components.findall("label")) == models
    # Apart from translated strings, both artifacts must be identical.
    for element in xml.iter():
        element.attrib.pop("text", None)
    return ET.tostring(xml)


def verify_routes():
    rows = [line.strip() for line in (ROOT / HEADER).read_text(encoding="utf-8").splitlines()
            if line.startswith("    {")]
    assert len(rows) == len(EXPECTED)
    for index, (key, app, state, model, en, ru) in enumerate(EXPECTED):
        weight = 230 + index
        expected = f'{{{index + 1}, {app}, {state}, {model}, {weight}, "{key}", "{en}", "{ru}"}},'
        assert rows[index] == expected
        english = verify_entry(ROOT / MENU / "en" / f"{key}.xml", en, weight, state, model, 0)
        russian = verify_entry(ROOT / MENU / "ru" / f"{key}.xml", ru, weight, state, model, 1)
        assert english == russian


def verify_generation(root):
    main = runpy.run_path(str(TOOL))["main"]

    def rejected(reason, args=("--check",)):
        try:
            main(list(args), root)
        except SystemExit as error:
            assert str(error).startswith(reason), error
        else:
            raise AssertionError(f"Expected failure for {reason}")

    rejected("usage", ())
    rejected("usage", ("--write", "--check"))
    rejected("Missing or stale")
    assert not list(root.iterdir())
    main(["--write"], root)
    main(["--check"], root)
    assert len(list((root / MENU).rglob("*.xml"))) == 12
    first = root / MENU / "en/waze.xml"
    for path in (first, root / HEADER):
        good = path.read_bytes()
        path.write_bytes(good + b"\n")
        rejected("Missing or stale")
        assert path.read_bytes() == good + b"\n"
        main(["--write"], root)
        assert path.read_bytes() == good
    extra = root / MENU / "other/subdir/extra.XML"
    extra.parent.mkdir(parents=True)
    extra.write_bytes(b"unexpected")
    rejected("Unexpected menu file")
    rejected("Unexpected menu file", ("--write",))
    assert extra.read_bytes() == b"unexpected"
    extra.unlink()
    extra.symlink_to(first)
    rejected("Unexpected menu file")
    extra.unlink()
    first.rename(extra)
    first.symlink_to(extra)
    rejected("Unexpected symlink")
    rejected("Unexpected symlink", ("--write",))


if __name__ == "__main__":
    with patch.object(sys, "argv", [str(TOOL), "--check"]):
        runpy.run_path(str(TOOL), run_name="__main__")
    verify_routes()
    with tempfile.TemporaryDirectory() as temp:
        verify_generation(Path(temp).resolve())
    print("Verified 6 offline My Vehicle routes in English and Russian.")
