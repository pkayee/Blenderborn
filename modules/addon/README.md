# Add-ons

Add-ons extend Blenderborn the way Blender's do: new windows, tabs, editors, panels, menus and commands. Switch them on in **Edit > Add-ons**.

An add-on is a folder in `Data/SKSE/Plugins/Blenderborn/addons` with an `addon.json` and a DLL. It runs inside the game with full access to your computer, like any SKSE plugin, so only switch on ones you trust.

- [include](include/README.md): the header. All an add-on needs.
- [hello](hello/README.md): a short example that uses everything. Start here.
- [wardrobe](wardrobe/README.md): changes actors' clothes, with everything Modex finds in your load order.

## Make one

The full guide, with every function: [docs/ADDONS.md](../../docs/ADDONS.md). In short:

1. Copy `hello` to a new folder here, and change `addon.json` and the ids in the code.
2. Add `blenderborn_addon(yourname yourname/yourname.cpp)` to [CMakeLists.txt](CMakeLists.txt).
3. Build. The add-on is in the mod's zip.

Outside this project, compile one file into a DLL with `blenderborn_addon.h` on the include path. No CommonLib or ImGui is needed.

| `addon.json` | |
|---|---|
| `id` | Short and unique. Also the default for `library` |
| `library` | The DLL's name without `.dll` |
| `api` | `1` |
| `name`, `version`, `author`, `category`, `description`, `website` | Shown in the list. Read without running the add-on |

## Compared with Blender

| Blender | Here |
|---|---|
| `bl_info` | `addon.json` |
| `register()`, `unregister()` | `blenderborn_register`, `blenderborn_unregister` |
| `Operator` with `poll` and `execute` | `add_operator`. In F3 search, and users can change its shortcut |
| `Panel` with `bl_space_type` | `add_panel` |
| Workspaces | `add_workspace`, with a line of text for the layout |
| `Menu`, `menu.append` | `add_menu` |
| `bpy.app.handlers` | `add_handler` |
| `AddonPreferences` | A panel in `BB_SPACE_PREFERENCES`, and `set_setting` |
| Custom properties | `set_project_data`, saved in the film |
| `layout.prop`, `layout.operator` | The functions of `BB_Ui` |

Unlike Blender, add-ons can also have floating windows and whole new editors. They are DLLs, not scripts, so changes need a rebuild. A DLL can be replaced while its add-on is switched off.

## What happens when one misbehaves

- Whatever it added disappears when it is switched off, even if it forgets to clean up.
- Lists and groups it leaves open in its interface are closed for it.
- If the game closes while an add-on is starting, that add-on is off next time.
- It cannot take shortcuts, commands or tabs that already exist.
- A crash inside its code still takes the game down. Nothing can prevent that for a DLL.
