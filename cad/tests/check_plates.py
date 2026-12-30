"""Read the 3MF packages independently and match every triangle to its print STL."""

import argparse
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZipFile

import numpy as np
import trimesh

from _project import ROOT
from verify import require


def read_matrix(s):
    v = np.fromstring(s, sep=" ").reshape(4, 3)
    require(np.array_equal(v[:3], np.eye(3)), "preserve the print orientations")
    return v[3]


def read_plate(folder, name):
    with ZipFile(folder / (name + ".3mf")) as z:
        require(
            set(z.namelist())
            == {
                "[Content_Types].xml",
                "_rels/.rels",
                "3D/3dmodel.model",
                "Metadata/model_settings.config",
            },
            "unexpected project data",
        )
        model = ET.fromstring(z.read("3D/3dmodel.model"))
        cfg = ET.fromstring(z.read("Metadata/model_settings.config"))
    require(model.get("unit") == "millimeter", "units")
    ids = {node.get("id"): node for node in model.findall(".//{*}object")}
    envelopes = []
    result = []
    for item in model.iterfind(".//{*}item"):
        key = item.get("objectid")
        shift = read_matrix(item.get("transform"))
        base = cfg.find(f'object[@id="{key}"]')
        parts = []
        bounds = []
        for i, c in enumerate(ids[key].iterfind(".//{*}component")):
            uid = c.get("objectid")
            require("transform" not in c.attrib, "local registration")
            obj = ids[uid]
            title = obj.get("name")
            tag = base.find(f'part[@id="{uid}"]/metadata[@key="extruder"]')
            require(
                int(obj.get("pindex")) == i and int(tag.get("value")) == i + 1, "palette mismatch"
            )
            vs = np.asarray(
                [[float(e.get(k)) for k in ("x", "y", "z")] for e in obj.iterfind(".//{*}vertex")]
            )
            fs = np.asarray(
                [
                    [int(e.get(k)) for k in ("v1", "v2", "v3")]
                    for e in obj.iterfind(".//{*}triangle")
                ]
            )
            ref = trimesh.load(folder / "STL" / (title + ".stl"), force="mesh")
            require(ref.is_volume and np.array_equal(ref.faces, fs), title + " topology")
            require(np.allclose(ref.vertices, vs, rtol=0, atol=0.000001), title + " geometry")
            placed = ref.bounds + shift
            require(abs(placed[0, 2]) < 0.0001, title + " bed contact")
            require(
                np.min(placed[0, :2]) > 12 and np.max(placed[1, :2]) < 244, title + " bed bounds"
            )
            parts.append(title)
            bounds.append(placed)
        footprint = np.array([np.min(bounds, axis=(0, 1)), np.max(bounds, axis=(0, 1))])
        for old in envelopes:
            require(
                np.any(old[0, :2] > footprint[1, :2] + 4)
                or np.any(footprint[0, :2] > old[1, :2] + 4),
                "plate spacing",
            )
        envelopes.append(footprint)
        result.append(parts)
    return result


def plates(root):
    folder = root / "print"
    require(
        read_plate(folder, "01_Body")
        == [["01_Monocoque"], ["03_Chassis"], ["04_Carrier"], ["05_Keepers"]],
        "main plate",
    )
    require(
        read_plate(folder, "02_Badge_AMS") == [["02_Badge", "02_Wordmark"]], "one registered badge"
    )
    require(
        read_plate(folder, "00_Fit")
        == [
            [n]
            for n in (
                "T1_Seat",
                "T2_Receiver",
                "T3_Ports",
                "05_Keepers",
                "04_Carrier",
                "Custom_Blank",
            )
        ],
        "test plate",
    )
    count = 3
    if (folder / "STL" / "06_Bezel.stl").exists():
        require(read_plate(folder, "03_Bezel") == [["06_Bezel"]], "separate surround plate")
        count += 1
    require(len(list(folder.glob("*.3mf"))) == count, "Unexpected plate count")
    print(root.name, count, "geometry-only 3MFs agree with the print STLs")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("folder", nargs="?", type=Path, default=ROOT)
    cli.add_argument("--all", action="store_true")
    args = cli.parse_args()
    plates(args.folder)
    if args.all:
        for folder in ("framed", "flush", "framed-flush"):
            plates(args.folder / folder)
    print("PASS")
