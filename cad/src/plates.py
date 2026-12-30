"""Geometry-only 3MF. No printer profile, job, filament recipe or slicer settings."""

import xml.etree.ElementTree as ET
from xml.sax.saxutils import escape
from zipfile import ZIP_DEFLATED, ZipFile

import numpy as np
import trimesh


def layouts(p):
    # Part positions are centres of bounds. Use the same coordinates on the
    # 256 mm bed as the first successful build. Centre the larger frame inboard.
    plates = {
        "01_Body": [
            ("01_Monocoque", 100.367 if p.exposed else 95.3, 88.317),
            ("03_Chassis", 101.361, 175.742),
            ("04_Carrier", 199.402, 121.233),
            ("05_Keepers", 198, 185),
        ],
        "02_Badge_AMS": [("02_Badge+02_Wordmark", 128, 128)],
        "00_Fit": [
            ("T1_Seat", 88, 88),
            ("T2_Receiver", 88, 154),
            ("T3_Ports", 88, 193),
            ("05_Keepers", 198, 197),
            ("04_Carrier", 198, 88),
            ("Custom_Blank", 198, 153),
        ],
    }
    if not p.exposed:
        plates["03_Bezel"] = [("06_Bezel", 128, 128)]
    return plates


TYPES = """<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
  <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
  <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>
  <Default Extension="config" ContentType="application/octet-stream"/>
</Types>"""
RELS = """<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>
</Relationships>"""
MODEL = """<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xml:lang="en-US"
 xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02"
 xmlns:BambuStudio="http://schemas.bambulab.com/package/2021">
 <metadata name="Application">deckz CAD</metadata>
 <metadata name="BambuStudio:3mfVersion">1</metadata>
 <metadata name="Title">deckz / {title}</metadata>
 <resources>{resources}</resources>
 <build>{build}</build>
</model>"""
IDENTITY = "1 0 0 0 1 0 0 0 1 "


def metadata(node, **kwargs):
    for k, v in kwargs.items():
        ET.SubElement(node, "metadata", key=k, value=str(v))


def meshxml(uid, name, mesh, material):
    vs = "".join(f'<vertex x="{x:.10g}" y="{y:.10g}" z="{z:.10g}"/>\n' for x, y, z in mesh.vertices)
    ts = "".join(f'<triangle v1="{i}" v2="{j}" v3="{k}"/>\n' for i, j, k in mesh.faces)
    return (
        f'<object id="{uid}" type="model" name="{name}" pid="1" pindex="{material}"><mesh><vertices>\n'
        f"{vs}</vertices><triangles>\n{ts}</triangles></mesh></object>\n"
    )


def write_plate(title, stls, to, layout):
    configs = ET.Element("config")
    builds = []
    colours = '<base name="Graphite" displaycolor="#252A30"/>'
    if any("+" in c for c, _, _ in layout):
        colours += '<base name="Ivory" displaycolor="#F8F7ED"/>'
    objs = ['<basematerials id="1">' + colours + "</basematerials>"]
    items = []
    occupied = []
    uid = 2
    for combo, cx, cy in layout:
        names = combo.split("+")
        chunks = [trimesh.load(stls / (name + ".stl"), force="mesh") for name in names]
        bounds = chunks[0].bounds
        shift = np.array([cx, cy, 0.0]) - np.r_[bounds.mean(axis=0)[:2], bounds[0, 2]]
        moved = bounds + shift
        assert np.all(moved[0, :2] >= 21) and np.all(moved[1, :2] < 249), "Plate margin"
        for old in occupied:
            assert np.any(old[0, :2] >= moved[1, :2] + 5) or np.any(moved[0, :2] >= old[1, :2] + 5)
        occupied.append(moved)
        parent = uid + len(names)
        title2 = names[0].replace("_", " ")
        obj = ET.SubElement(configs, "object", id=str(parent))
        metadata(obj, name=title2, extruder=1)
        comps = []
        for i, (name, mesh) in enumerate(zip(names, chunks, strict=True)):
            assert mesh.is_volume
            objs.append(meshxml(uid, name, mesh, i))
            comps.append(f'<component objectid="{uid}"/>')
            part = ET.SubElement(obj, "part", id=str(uid), subtype="normal_part")
            metadata(part, name=name, extruder=i + 1, matrix="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1")
            ET.SubElement(
                part,
                "mesh_stat",
                face_count=str(len(mesh.faces)),
                edges_fixed="0",
                degenerate_facets="0",
                facets_removed="0",
                facets_reversed="0",
                backwards_edges="0",
            )
            uid += 1
        objs.append(
            f'<object id="{parent}" type="model" name="{title2}"><components>'
            + "".join(comps)
            + "</components></object>\n"
        )
        move = IDENTITY + " ".join(f"{u:.10g}" for u in shift)
        builds.append(f'<item objectid="{parent}" transform="{move}"/>')
        items.append(parent)
        uid += 1
    plate = ET.SubElement(configs, "plate")
    metadata(plate, plater_id=1, plater_name=title.replace("_", " "), locked="false")
    for i, ident in enumerate(items):
        metadata(
            ET.SubElement(plate, "model_instance"),
            object_id=ident,
            instance_id=0,
            identify_id=i + 1,
        )
    ET.SubElement(configs, "assemble")
    ET.indent(configs)
    xml = MODEL.format(title=escape(title), resources="".join(objs), build="".join(builds))
    with ZipFile(to / (title + ".3mf"), "w", compression=ZIP_DEFLATED, compresslevel=7) as z:
        z.writestr("[Content_Types].xml", TYPES)
        z.writestr("_rels/.rels", RELS)
        z.writestr("3D/3dmodel.model", xml)
        z.writestr(
            "Metadata/model_settings.config",
            ET.tostring(configs, encoding="utf-8", xml_declaration=True),
        )


def export_plates(p, folder):
    for title, layout in layouts(p).items():
        write_plate(title, folder / "STL", folder, layout)
