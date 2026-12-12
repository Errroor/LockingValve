"""Read a vendor-exported XPRT without executing the model or embedded code."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import xml.etree.ElementTree as ET


def string(text):
    """Decode the backtick strings and #character escapes used in XPRT."""
    text = text or ""
    tokens = re.findall(r"`([^`]*)`|#(\d+)", text)
    if not tokens:
        return text.strip()
    return "".join(chunk if not number else chr(int(number))
                   for chunk, number in tokens)


def field(element, tag):
    return string(element.findtext(tag, ""))


def properties(element):
    result = {}
    for data in element.findall("custom_props/data"):
        value = data.find("value")
        if value is not None and len(value):
            result[field(data, "name")] = {
                child.tag: string(child.text) for child in value
            }
        else:
            result[field(data, "name")] = (field(data, "textvalue")
                                         or field(data, "value"))
    return result


def describe(element):
    return {
        "name": field(element, "name"),
        "class": field(element, "class_name"),
        "properties": properties(element),
        "ports": [
            {"index": index, "name": field(port, "name"),
             "mode": field(port, "mode")}
            for index, port in enumerate(element.findall("ports/port"))
        ],
    }


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def inspect(source, xml):
    root = ET.parse(xml).getroot()
    page = root.find("project/page")
    if page is None:
        raise ValueError("No project/page in vendor export")
    objects = page.findall("object")
    index = {field(obj, "name"): obj for obj in objects}
    wires = []
    for obj in objects:
        if field(obj, "obj_type") != "101":
            continue
        edge = {"wire": field(obj, "name")}
        for side, prefix in [("from", "start"), ("to", "end")]:
            name = field(obj, prefix + "_bl_name")
            port_index = int(field(obj, prefix + "_port_index"))
            edge[side] = name
            edge[side + "_port_index"] = port_index
            ports = index[name].findall("ports/port") if name in index else []
            if 0 <= port_index < len(ports):
                edge[side + "_port"] = field(ports[port_index], "name")
        wires.append(edge)

    steps = []
    for obj in objects:
        if field(obj, "class_name") != "Ступенька":
            continue
        name = field(obj, "name")
        direct = [edge for edge in wires if edge["from"] == name]
        if not direct:
            raise ValueError("Unconnected step: " + name)
        destinations = {edge["to"] for edge in direct}
        following = [edge for edge in wires if edge["from"] in destinations]
        neighbours = {edge["to"] for edge in following} | destinations
        other_inputs = [edge for edge in wires
                        if edge["to"] in destinations and edge["from"] != name]
        neighbours |= {edge["from"] for edge in other_inputs if edge["from"]}
        record = describe(obj)
        record.update({"connections": direct, "following_connections": following,
                       "other_inputs": other_inputs,
                       "neighbours": [describe(index[n]) for n in sorted(neighbours)
                                      if n in index]})
        steps.append(record)

    def origin(wire, seen=()):
        name = field(wire, "name")
        if name in seen:
            raise ValueError("Cycle in branch metadata: " + name)
        source_name = field(wire, "start_bl_name")
        chain = [name]
        if source_name:
            return source_name, int(field(wire, "start_port_index")), chain
        parent_index = int(field(wire, "parent_wire_index"))
        if not 0 <= parent_index < len(objects):
            return "", -1, chain
        parent = objects[parent_index]
        if field(parent, "obj_type") != "101":
            raise ValueError("Branch parent is not a wire: " + name)
        source_name, port, parent_chain = origin(parent, seen + (name,))
        return source_name, port, chain + parent_chain

    macros = []
    for obj in objects:
        if field(obj, "class_name") != "Субмодель":
            continue
        label = next((field(d, "value") for d in obj.findall("visual_props/data")
                      if field(d, "name") == "LabelText"), "")
        states = [describe(child) for child in obj.findall("page/object")
                  if field(child, "class_name") == "Интегратор"]
        inputs = []
        ports = obj.findall("ports/port")
        for wire in objects:
            if field(wire, "end_bl_name") != field(obj, "name"):
                continue
            source_name, source_port, chain = origin(wire)
            source_obj = index.get(source_name)
            target_port = int(field(wire, "end_port_index"))
            record = {"port_index": target_port,
                      "port_name": field(ports[target_port], "name"),
                      "source_name": source_name, "source_port_index": source_port,
                      "via_wires": chain}
            if source_obj is not None:
                record["source_class"] = field(source_obj, "class_name")
                record["source_properties"] = {
                    key: value for key, value in properties(source_obj).items()
                    if key in {"a", "t", "y0", "yk", "k", "x0"}
                }
            inputs.append(record)
        macros.append({"name": field(obj, "name"), "label": label,
                       "integrators": states, "inputs": inputs})

    all_states = [properties(obj).get("x0", "")
                  for obj in root.findall(".//object")
                  if field(obj, "class_name") == "Интегратор"]
    constants = [describe(obj) for obj in objects
                 if field(obj, "class_name") == "Константа"]
    return {
        "source": {"name": source.name, "bytes": source.stat().st_size,
                   "sha256": sha(source)},
        "vendor_export": {"name": xml.name, "bytes": xml.stat().st_size,
                          "sha256": sha(xml)},
        "method": "Static reading of SimInTech XPRT; no calculation or embedded script execution.",
        "limitations": [
            "Stored settings describe this saved file, not historical runs or figure 16.",
            "Thermal-submodel branch origins are followed through explicit zero-based parent_wire_index metadata; other edges retain raw names.",
            "No physical validation, parameter fitting or automatic 2D boundary conversion.",
        ],
        "top_level_object_count": len(objects),
        "step_count": len(steps),
        "steps": steps,
        "thermal_submodels": macros,
        "all_integrator_initial_values": dict(Counter(all_states)),
        "top_level_constants": constants,
        "physical_validation_checked": False,
        "figure_16_run_identified": False,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True, type=Path)
    parser.add_argument("--xml", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    result = inspect(args.source, args.xml)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n",
                           encoding="utf-8")
    print(json.dumps({"steps": result["step_count"],
                      "submodels": len(result["thermal_submodels"]),
                      "source_sha256": result["source"]["sha256"]}))


if __name__ == "__main__":
    main()
