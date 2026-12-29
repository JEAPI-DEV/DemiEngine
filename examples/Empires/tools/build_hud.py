"""Maintain the in-game layout from the supplied December 2026 references."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FONT = "asset://empires/ui"


def node(identifier, kind, x, y, width, height, **values):
    return dict(id=identifier, type=kind, at=[x, y], size=[width, height], **values)


def label(identifier, text, x, y, width, height=24, size=16, color="#ffffff"):
    return node(identifier, "label", x, y, width, height, text=text, font=FONT,
                font_size=size, text_color=color, text_vertical_alignment="center")


def button(identifier, text, x, y, width=100, height=34, color="#292929ee", radius=5):
    return node(identifier, "button", x, y, width, height, text=text, font=FONT,
                font_size=15, action="empires_action", background_color=color,
                hover_color="#505050", text_color="#ffffff", corner_radius=radius,
                border_width=1, border_color="#777777", blocks_pointer=True)


def image(identifier, name, x, y, width=72, height=64):
    return node(identifier, "image", x, y, width, height, texture="asset://empires/icons/" + name)


def symbol(identifier, name, x, y, size=20):
    return node(identifier, "image", x, y, size, size, texture="asset://empires/ui_icons/" + name)


def icon_button(identifier, name, title, key, x, y, size=38, color="#292929ee"):
    result = button(identifier, "", x, y, size, size, color)
    result["accessibility_label"] = title + (" / " + key if key else "")
    result["children"] = [symbol(identifier + "_symbol", name, 8, 5, size - 16)]
    if key:
        result["children"].append(label(identifier + "_key", key, 0, size - 12, size, 12, 8))
        result["children"][-1]["text_alignment"] = "center"
    return result


def card(identifier, name, caption, x, y, width=64, height=72):
    result = button(identifier, "", x, y, width, height)
    result["accessibility_label"] = name.replace("_", " ") + ": " + caption
    result["children"] = [image(identifier + "_icon", name, 2, 0, width - 4, height - 19),
                           label(identifier + "_caption", caption, 0, height - 21, width, 20, 10)]
    result["children"][-1]["text_alignment"] = "center"
    return result


children = [
    node("test_banner", "label", 12, 72, 254, 28, text="AUTOMATED TEST", font=FONT,
         font_size=15, text_color="#ffdf70", background_color="#151515df", visible=False),
    label("brand", "EMPIRES", 14, 8, 160, 30, 18),
    node("counters", "panel", 520, 8, 242, 32, background_color="#202020ee",
         border_width=1, border_color="#555555", corner_radius=6, children=[
             symbol("population_icon", "people", 9, 7, 18),
             label("population", "1/5", 31, 0, 51, 32, 16),
             label("match_time", "00:00", 96, 0, 70, 32, 16),
             symbol("coins_icon", "coin", 170, 6, 20),
             label("coins", "650", 194, 0, 46, 32, 16, "#ffe450"),
             node("income_badge", "panel", 172, 28, 62, 14, background_color="#242424dd", corner_radius=3,
                  children=[label("income", "+180/min", 2, 0, 60, 14, 9, "#bebebe")]),
         ]),
    icon_button("help", "book", "Help", "", 1214, 10, 26),
    icon_button("lobby_toggle", "exit", "Return to lobby", "", 1244, 10, 30, "#cf403c"),
    label("hint", "Defend your Core. Destroy enemy Cores to win.", 360, 117, 570, 22, 12),
]
rows = []
team_colors = ["#29bded", "#e4483e", "#e5bf37", "#b05ceb", "#3dcc61", "#f064ad"]
for index, color in enumerate(team_colors, 1):
    rows.append(node("player_row_" + str(index), "panel", (index - 1) * 62, 0, 56, 61,
                     background_color="#252525c0", border_color=color, border_width=2, corner_radius=9,
                     children=[image("player_avatar_" + str(index), "core", 3, 0, 50, 42),
                               label("player_name_" + str(index), "Commander", 3, 38, 50, 11, 8),
                               label("player_score_" + str(index), "Core", 3, 49, 50, 10, 7)]))
children.append(node("players_panel", "container", 454, 55, 372, 64, children=rows))
minimap_nodes = [node("minimap_image", "image", 0, 0, 186, 158, texture="asset://empires/minimaps/1001")]
for index, color in enumerate(team_colors, 1):
    minimap_nodes.append(node("mini_core_" + str(index), "circle", 0, 0, 4, 4, radius=2, color=color, visible=False))
children.extend([
    node("minimap", "panel", 5, 514, 202, 200, background_color="#292929f0",
         border_width=2, border_color="#aaaaaa", corner_radius=5, blocks_pointer=True,
         children=[label("map_title", "FRONTIER", 8, 2, 186, 18, 10),
                   node("minimap_tiles", "container", 8, 27, 186, 158, children=minimap_nodes)]),
    icon_button("home", "home", "Home", "H", 212, 514),
    icon_button("army", "army", "Select army", "T", 212, 556),
    icon_button("cancel", "cancel", "Cancel selection", "Z", 212, 598),
    button("build", "BUILD  [B]", 1112, 680, 162, 34),
    label("status", "Left click selects and orders. Right click cancels.", 8, 473, 405, 34, 11),
    node("selection_panel", "panel", 475, 604, 326, 110, background_color="#292929f2",
         border_width=1, border_color="#8d8d8d", corner_radius=5, blocks_pointer=True,
         visible=False, children=[
             image("selection_portrait", "core", 5, 5, 80, 78),
             node("selection_health_bg", "panel", 7, 88, 76, 14, background_color="#141414",
                  children=[node("selection_health_fill", "rect", 0, 0, 76, 14, background_color="#3dce28"),
                            label("selection_health", "1400/1400", 2, 0, 74, 14, 10)]),
             label("selection", "Core", 94, 4, 174, 24, 19),
             label("selection_description", "Protect your Core.", 94, 29, 170, 45, 12),
             node("selection_stats_bg", "panel", 267, 5, 54, 100, background_color="#191919b0",
                  corner_radius=6, children=[
                      node("stat_income_row", "container", 3, 5, 49, 26, children=[symbol("stat_income_icon", "coin", 0, 3, 14), label("stat_income", "", 17, 0, 32, 22, 10)]),
                      node("stat_attack_row", "container", 3, 35, 49, 26, children=[symbol("stat_attack_icon", "attack", 0, 3, 14), label("stat_attack", "", 17, 0, 32, 22, 10)]),
                      node("stat_range_row", "container", 3, 65, 49, 26, children=[symbol("stat_range_icon", "range", 0, 3, 14), label("stat_range", "", 17, 0, 32, 22, 10)]),
                  ]),
             button("sell", "SELL", 132, 80, 112, 25, "#ef4242"),
         ]),
    icon_button("stop", "stop", "Stop unit", "X", 418, 607, 48),
    node("commands", "container", 580, 513, 180, 85, children=[
        card("train_builder", "builder", "Builder / 70", 0, 0),
        card("train_gunner", "gunner", "Gunner / 95", 0, 0),
        card("train_tank", "tank", "Tank / 250", 0, 0),
        card("train_boat", "gunboat", "Boat / 220", 0, 0),
        card("train_builder_boat", "builder_boat", "Builder boat / 130", 0, 0),
    ]),
])
for item in children:
    if item["id"] == "build":
        item["children"] = [symbol("build_symbol", "construction", 10, 6, 23)]
    if item["id"] == "hint":
        item["text_alignment"] = "center"
    if item["id"] == "status":
        item["text_wrap"] = "word"
groups = [
    ("INCOME", "#69af38", [("farm", "farm", "120"), ("oil", "oil_pump", "280"),
                             ("mine", "gold_mine", "180"), ("rig", "oil_rig", "600")]),
    ("CIVILIAN", "#ab895d", [("house", "house", "100"), ("hospital", "hospital", "180")]),
    ("PRODUCE", "#4e69a9", [("camp", "training_camp", "180"), ("factory", "vehicle_factory", "320"),
                              ("harbor", "harbor", "220")]),
    ("DEFENSE", "#b8bf98", [("turret", "turret", "200"), ("wall", "wall", "45")]),
]
build_children = [label("build_title", "BUILD MENU", 12, 3, 155, 22, 13)]
offset = 29
for category, color, entries in groups:
    build_children.append(node("category_" + category, "panel", 5, offset, 171, 19,
                               background_color=color, corner_radius=3,
                               children=[label("caption_" + category, category, 6, 0, 160, 19, 11, "#27302a")]))
    offset += 23
    for index, (kind, model, price) in enumerate(entries):
        build_card = card("build_" + kind, model, price, 5 + index % 3 * 57,
                          offset + index // 3 * 64, 53, 60)
        build_card["children"].append(label("build_" + kind + "_limit", "", 30, 2, 22, 12, 8))
        build_children.append(build_card)
    offset += ((len(entries) + 2) // 3) * 64 + 4
children.append(node("build_panel", "panel", 1094, 677 - offset, 181, offset, visible=False,
                     background_color="#292929f2", border_width=1, border_color="#909090",
                     corner_radius=5, blocks_pointer=True, children=build_children))

for item in children:
    if item["id"] == "selection_panel":
        for child in item["children"]:
            if child["id"] == "selection_description":
                child["text_wrap"] = "word"

# Only implemented destinations are shown: solo, custom matches and node discovery.
lobby = [
    label("lobby_title", "EMPIRES", 22, 14, 245, 40, 26),
    node("play_tab", "panel", 584, 10, 112, 48, background_color="#df245f", corner_radius=4,
         children=[label("play_tab_caption", "PLAY", 34, 3, 80, 42, 23)]),
    button("close_lobby", "BACK", 1150, 18, 106, 34),
    button("lobby_solo", "SKIRMISH", 399, 76, 150, 34),
    button("lobby_custom", "CUSTOM", 555, 76, 150, 34),
    button("lobby_servers", "SERVERS", 711, 76, 150, 34),
    label("connection_status", "Not connected", 20, 130, 248, 72, 13, "#b2b2b2"),
    label("name_caption", "COMMANDER", 20, 213, 230, 21, 12),
    node("player_name", "text_input", 20, 239, 230, 34, text="Commander", font=FONT,
         font_size=15, background_color="#343434", text_color="#ffffff"),
    label("server_label", "Server address / port", 20, 303, 230, 22, 12),
    node("server_host", "text_input", 20, 332, 230, 34, text="127.0.0.1", font=FONT,
         font_size=15, background_color="#343434", text_color="#ffffff"),
    node("server_port", "text_input", 20, 375, 98, 34, text="39430", font=FONT,
         font_size=15, background_color="#343434", text_color="#ffffff"),
    button("connect", "CONNECT", 128, 375, 122, 34, "#177fb2"),
    label("secure_label", "Encrypted lobby, game and node links", 20, 422, 230, 48, 12, "#a6c4ac"),
    node("lobby_content", "panel", 292, 134, 814, 516, background_color="#161616e8",
         border_width=1, border_color="#484848", corner_radius=6, children=[
             label("browser_title", "CUSTOM MATCHES", 20, 12, 760, 30, 23),
             button("node_cycle", "Node: connect first", 20, 58, 774, 34),
             node("room_list", "container", 20, 105, 774, 244),
             button("room_next", "More rooms", 652, 352, 142, 26),
             button("map_next", "Map: Verdant Frontier  >", 20, 351, 430, 27),
             label("room_status", "Connect to browse rooms, or play a solo skirmish.", 20, 384, 774, 42, 13),
             node("room_name", "text_input", 20, 438, 245, 34, text="Frontier skirmish", font=FONT,
                  font_size=15, background_color="#343434", text_color="#ffffff"),
             node("room_password", "text_input", 279, 438, 185, 34, text="", placeholder="Optional password", font=FONT,
                  font_size=15, background_color="#343434", text_color="#ffffff"),
             button("create", "CREATE", 478, 438, 148, 34, "#248f3d"),
             button("start", "START", 640, 438, 154, 34, "#177fb2"),
             button("leave", "LEAVE ROOM", 640, 480, 154, 28),
         ]),
    node("solo_content", "panel", 292, 134, 814, 516, visible=False, background_color="#161616e8",
         border_width=1, border_color="#484848", corner_radius=6, children=[
             label("solo_title", "SOLO SKIRMISH", 24, 18, 760, 36, 25),
             image("solo_core", "core", 94, 72, 235, 235),
             image("solo_troops", "gunner", 435, 72, 235, 235),
             button("solo_map_next", "Verdant Frontier  >", 220, 312, 370, 36),
             label("solo_map_description", "Broad lowlands, northern terraces and a defensible eastern plateau.", 70, 360, 674, 42, 14),
             button("solo_seats", "6 PLAYERS / empty seats become AI", 220, 403, 370, 28),
             button("solo", "PLAY VS AI", 230, 449, 350, 50, "#248f3d"),
         ]),
    label("lobby_footer", "DemiEngine / Hex strategy multiplayer probe", 20, 678, 900, 26, 13, "#929292"),
]
# Keep the solo action available to the E2E harness and on the default page.
children.append(node("lobby", "panel", 0, 0, 1280, 720, background_color="#0b0b0bf5",
                     blocks_pointer=True, children=lobby))
children.append(node("selection_box", "panel", 0, 0, 0, 0, visible=False,
                     background_color="#42bded22", border_color="#6ed9ff", border_width=1,
                     blocks_pointer=False, accessibility_hidden=True))
(ROOT / "scenes" / "main.hud.json").write_text(json.dumps({
    "format_version": 1, "canvas_size": [1280, 720], "children": children,
}, indent=2) + "\n")
