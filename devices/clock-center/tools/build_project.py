"""Write the clock-center KiCad project files (hardware/clock-center{,-panel,-usb}.kicad_pro).

Run from devices/clock-center:  python3 -B tools/build_project.py

Settings start from the accepted modules/32bit MCU board project (same KiCad 10 defaults, ERC/DRC
severities, Default / Power / USB_HS net classes) with this device's names and rails, the
repository's 1.0 mm copper-to-edge clearance and no hole under 0.3 mm (root AGENTS.md). Re-running
overwrites them: once a board is being placed / routed by hand, edit its .kicad_pro in KiCad instead.
"""
import json
from pathlib import Path

MODULE = Path(__file__).resolve().parents[1]
TEMPLATE = MODULE.parents[1] / 'modules/32bit/hardware/s4/32bit-mcu.kicad_pro'

PROJECTS = {
    'clock-center': dict(rails=['GND', '+5V', '+3V3', '+1V1', '/VBUS_PC', '/VREG_LX'],
                         usb=['/USB_DP', '/USB_DM', '/USB_C_DP', '/USB_C_DM']),
    'clock-center-panel': dict(rails=['GND', '+3V3'], usb=[]),
    'clock-center-usb': dict(rails=['GND', '+5V', '/VBUS_PWR', '/VBUS_PC'], usb=['/USB_C_DP', '/USB_C_DM']),
}


def project(name, rails, usb):
    d = json.loads(TEMPLATE.read_text())
    d['meta']['filename'] = f'{name}.kicad_pro'
    rules = d['board']['design_settings']['rules']
    rules['min_copper_edge_clearance'] = 1.0
    rules['min_through_hole_diameter'] = 0.3
    # every ERC check on (the template ignores four of them): footprint filters, single global labels,
    # four-way junctions and SPICE models are reported as warnings too
    for key in ('footprint_filter', 'single_global_label', 'four_way_junction', 'simulation_model_issue'):
        d['erc']['rule_severities'][key] = 'warning'
    d['net_settings']['netclass_patterns'] = [{'netclass': 'USB_HS', 'pattern': p} for p in usb] + \
                                             [{'netclass': 'Power', 'pattern': p} for p in rails]
    if not usb:
        d['net_settings']['classes'] = [c for c in d['net_settings']['classes'] if c['name'] != 'USB_HS']
    sheet = d['schematic']['top_level_sheets'][0]
    sch = (MODULE / 'hardware' / f'{name}.kicad_sch').read_text()
    root_uuid = sch.split('(uuid "', 1)[1].split('"', 1)[0]
    d['schematic']['top_level_sheets'] = [dict(sheet, filename=f'{name}.kicad_sch', name=name, uuid=root_uuid)]
    d['boards'] = []
    return d


def main():
    for name, cfg in PROJECTS.items():
        out = MODULE / 'hardware' / f'{name}.kicad_pro'
        out.write_text(json.dumps(project(name, cfg['rails'], cfg['usb']), indent=2) + '\n')
        print(out)


if __name__ == '__main__':
    main()
