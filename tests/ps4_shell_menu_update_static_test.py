#!/usr/bin/env python3
"""Keep managed allocation out of the retained ShellUI tile update path."""

from pathlib import Path


SOURCE = Path(__file__).resolve().parents[1] / "src/platform/ps4/display/shell/PuiBitmap.c"
FORBIDDEN = ("malloc(", "calloc(", "realloc(", "mono_array_new(", "mono_object_new(", "mono_gchandle_new(", "shell_probe_hide_bitmap_on_ui_thread(")


def function_body(source: str, name: str) -> str:
    start = source.index(f"static int {name}(")
    opening = source.index("{", start)
    depth = 1
    for index in range(opening + 1, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening + 1:index]
    raise AssertionError(f"unclosed {name}")


source = SOURCE.read_text()
update = function_body(source, "update_tiled_menu_canvas_on_ui_thread")
copy = function_body(source, "copy_menu_tile")
create = function_body(source, "create_menu_tile_on_ui_thread")
for token in FORBIDDEN:
    assert token not in update, f"tile update contains {token}"
    assert token not in copy, f"tile copy contains {token}"
assert "void *bufferBytes = mono_object_unbox(buffer);" in update
assert "if (!bufferBytes) return -8;" in update
assert "shell_menu_tile_buffers_changed(&tile->pixels)" in update
assert update.index("invoke_checked(retainedSetPixels") < update.index("shell_menu_tile_buffers_commit(&tile->pixels)")
assert "if (!invoke_checked(retainedSetPixels, texture, pixelArguments, NULL)) return -8;" in update
assert create.index("if (!invoke_checked(setPixels,") < create.index("shell_menu_tile_buffers_commit(&tile->pixels)")
assert "shell_menu_tile_buffers_init(&tile->pixels, tileBytes)" in create
assert "shell_menu_tile_buffers_release(&tile->pixels)" in source
print("ps4 ShellUI tile update static checks: ok")
