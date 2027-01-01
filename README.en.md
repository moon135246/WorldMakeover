[简体中文](README.md) · **English**　|　[User guide](发布/USER_GUIDE.en.md)

# World Makeover for Monster Hunter: World and Iceborne

Change how your hunter, other hunters and NPCs look on your screen. Pick a full armor set or mix individual pieces. For example, you can give the Pub Lass in Seliana the **Direwolf+** set with a **Thermae** waist piece and leave the Pub Arena Manager beside her in her usual outfit.

**[Download 1.2.1](https://github.com/moon135246/WorldMakeover/releases/download/v1.2.1/WorldMakeover-v1.2.1.zip)** · [Release notes](https://github.com/moon135246/WorldMakeover/releases/tag/v1.2.1) · [SHA-256](https://github.com/moon135246/WorldMakeover/releases/download/v1.2.1/SHA256SUMS-v1.2.1.txt) · [Full user guide](发布/USER_GUIDE.en.md) · [Changelog](CHANGELOG.md)

**Switch to English** · In standalone mode, press **PgUp** and click **English** beside the globe. With World Plugin Hub, choose **English** in the Hub or, on older versions, on the World Makeover page.

World Makeover changes only what you see. Your equipment stats and layered armor inventory stay the same. Other players see the same outfits as before and don't need to install anything.

![The English panel shows the Pub Lass wearing four Direwolf+ pieces and a Thermae waist piece.](docs/images/npc-mix.en.png)

*The arrow beside Waist marks the one piece that differs from the base set. Click that row to restore the Direwolf+ waist.*

## For players

### 1. Install and open the panel

The plugin runs on 64-bit Windows. Development and testing used the Steam version of Monster Hunter: World / Iceborne 15.23.00 (421810), Stracker's Loader, DX11 and DX12. You don't need BS, UBS or Lua.

1. Close the game. Download `WorldMakeover-v1.2.1.zip` from [Releases](https://github.com/moon135246/WorldMakeover/releases/latest). GitHub's **Source code** archives are for building the plugin.
2. Open the folder containing `MonsterHunterWorld.exe`. With **Stracker's Loader**, merge the ZIP's `nativePC` folder into that folder. With **Astera Loader**, merge **both** `nativePC` and `AsteraLoader` and enable `stracker_compat`.
3. Check that `nativePC/plugins/WorldMakeover.dll` is in place. Start the game and use the shortcut for your setup.

| Setup | Default shortcut |
| --- | --- |
| [World Plugin Hub](https://github.com/moon135246/WorldPluginHub) 1.0.4, 1.0.3, 1.0.0 or 0.4.0 | **Home** or **F9**, then select **World Makeover**. In a Chinese directory, look for **外观管理器** or **外观** in the compact sidebar. |
| World Plugin Hub 0.3.1 | **F10**, then select **外观管理器**. |
| Standalone, or the plugin hasn't connected to the Hub | **PgUp** while the game has focus. |

Once the plugin connects, the Hub controls the shortcut. Use your own Hub key if you changed it. **Light** and **Dark** are available in both layouts.

The globe button shows the language you can switch **to**. Standalone mode remembers your choice in `language.txt`. A Hub that supports language switching hides that button and controls both the directory entry and the page. Older Hub versions keep the button available. Your standalone preference stays separate.

Regardless of the interface language, search by Chinese name, English name or `pl` model ID. Switching languages preserves your target, search and list position. Armor, NPC and Handler outfit names come from the game's text tables. The plugin provides its own status messages.

### 2. Dress your hunter

1. Choose **My hunter** under **Target**. Press **Ctrl+F** and search for `Direwolf+` or `pl105_0000`.
2. **Click a set name to equip all five pieces. Click a part icon to change just that piece.** The list on the left marks your selection. The right side shows what has loaded.
3. To undo one piece, click its row on the right. Choose **Follow game** to clear all five overrides.

With the keyboard, use ↑ and ↓ to select a row, ← and → to move between the full set and individual parts, then **F**, **Enter** or **Space** to apply.

Your choices also appear when you highlight an existing save slot. Highlighting an empty slot or returning to the title screen ends the preview. Previewing an outfit leaves the save untouched.

### 3. Give one NPC a look that lasts through festivals

Select **Pub Lass npc710** and **Female**. Click **Direwolf+**, then the **Waist** icon in the **Thermae** row. The head, body, arms and legs stay Direwolf+. **Reset set** removes your edits to individual pieces and keeps the base set. **Original** returns her to the game's current outfit.

**Pub Arena Manager npc709** and **The Handler npc002** have separate entries. Choose a numbered NPC to change just that character. A **Model rule** can affect several NPCs who share a body model.

You can set up all four Astera and six Seliana Gathering Hub staff members before visiting. Each person's rule covers their regular outfit and all five festival outfits. [Find the staff member by ID](发布/USER_GUIDE.en.md#gathering-hub-staff).

### 4. Give the Handler a different look for each outfit

Select **The Handler npc002**. Under **Shared**, choose her usual look. To change only **Cute Demoness**, choose **Per outfit**, select that costume, then equip **Direwolf+** with a **Thermae** waist. Other costumes without their own rules still use the shared look. Switching back to **Shared** preserves the individual rules.

<details>
<summary>See the Handler's Per outfit controls in the dark theme</summary>

![Cute Demoness has four Direwolf+ pieces and a Thermae waist. Shared, Original and Reset set are available on the right.](docs/images/handler-costume.en.png)

</details>

The Housekeeper's fitting screen still shows the game's costumes. In the Gallery scene *Fateful Encounters*, the woman near the ship's window is **The Handler npc002**. The woman holding a drink at the start is **Serious Handler npc026**. You can change either look before or during playback when the game renders an identifiable actor in real time. [See the Gallery instructions](发布/USER_GUIDE.en.md#gallery-cutscenes).

### 5. Dress other hunters or have them match you

**All hunters · Local only** affects other hunters present in your scene and excludes you. To change just one person, use the area, slot and original armor shown in the target list. A hunter in the Gathering Hub may be in a different party.

| Individual setting | What happens |
| --- | --- |
| **Inherit** | Clear the personal choice for that part and use the group rule, including future changes. |
| **Original** | Keep that hunter's own piece even if the group rule changes it. |
| **Match me** | Copy the look your hunter has actually loaded, using the other hunter's male or female model. |
| Select a set or part | Pin that look for this hunter. It takes priority over the group rule. |

For example, choose **Match me** for the entire set, then pin just the **Thermae** waist. The other four pieces will continue to follow you. Individual rules expire when that hunter leaves. The next person in the same slot starts fresh.

<details>
<summary>See different rules on one hunter</summary>

![Hunter 5 keeps her original Dante head, matches your waist and inherits the group rule for her legs.](docs/images/peer-rules.en.png)

</details>

### 6. Check presets, shape keys and physics

Select **Shape keys** (or **Keys** in a narrow panel) to find models with shape key data. A **K** marks each part with keys. Select a specific hunter or NPC and open **Details** to see the loaded model, WorldDiff preset match, shape key controls and CTC physics data for each part.

If a waist accessory is missing after you mix sets, check the **Waist** row first. Does it show the model you intended? Does the preset include that model? [Read the status labels](发布/USER_GUIDE.en.md#presets-physics-and-status).

### 7. Use your hunter's face and hair

By default, regular NPCs and other hunters use your hunter's face, makeup and hairstyle when you change their outfits. They keep their own blinking, speech and head movements. Characters you haven't changed keep their own appearance.

- **One NPC** — Select the NPC by ID, open **Details**, then switch **My face & hair** to **Original face & hair**. The plugin saves the choice for that ID.
- **Other hunters** — Choose **All hunters · Local only** and use the face and hair button at the top right. To make an exception, open that hunter's **Details**. A personal choice lasts for the current visit. The **(group)** label means the group setting applies.

**Why did the face change but the hair stay the same?** Some mods use the game's face but include long hair in the headpiece. The plugin keeps that hair to avoid a second fringe. A face included with the mod also takes priority. If the base face or skeleton is incompatible, the character keeps their own look. Separate cutscene actors and the Housekeeper's preview do not borrow your face.

### 8. Update an armor mod while playing

After copying a mod, open **Installed**. A new Thermae mod should appear even while you are wearing Direwolf+. The **Presets** and **Shape keys** filters also update when the corresponding files are present.

If you replace a model at the same path while wearing it, finish copying the files and select the full set again, change equipment in the game or move to another area. NPCs and other hunters using the changed part refresh on your screen too. **Change areas to keep a mix of individual pieces.** [More on refreshing files](发布/USER_GUIDE.en.md#install-or-replace-an-armor-mod-while-playing).

### 9. Troubleshooting

**Why is the original skin showing through Claire's chest armor?** Use 1.1.4 or later. Keep the mod's matching `.evhl` file and the piece carrying its replacement face. Some Claire+ mods put the face in the arms. Swapping those arms out can bring back the original face so the character still has one. [Special heads and crossover sets](发布/USER_GUIDE.en.md#crossover-sets-and-special-heads).

**Why does a preset show a mismatch?** Check which version of the part is loaded. Claire+ with a female Thermae waist needs both the female Thermae waist model and its matching preset. A leftover preset will still appear in the list, but it cannot control the game's original waist model.

**Can a female hunter wear Ryu?** Yes. Since 1.1.3, the plugin uses the model the set actually provides. If an older build crashes at save selection after you picked Ryu, close the game and update the plugin. Keep your existing rules.

**Why does an outfit change stall with MHWI-HelmFace?** Support for heads mounted in the face slot started in 1.1.2. Version 1.1.3 added a check for heads that have just been detached. Update the plugin and check that you installed all files supplied with the mod.

**Do I need WorldDiff?** Basic outfit changes work independently. If you already use [Armor Variant Manager for World (WorldDiff)](https://github.com/moon135246/ArmorVariantManager-World), NPCs read saved presets for the parts they actually wear, including mixed sets. You don't need to create an NPC editing target.

**What happens to a temporary preset after a restart?** Each group uses its startup default. Groups without one keep their last working state. WorldDiff versions with Parts V1 can share dissolve settings across your hunter, other hunters and dressed NPCs. Older versions still sync visibility. If the plugin cannot identify the source of a matching part, changes take effect when WorldDiff saves the preset.

**Large triangles cover the screen when I switch outfits quickly.** Use 1.1.5 or later. The plugin loads large textures in batches, so the last few pieces may take a moment to appear. If the screen is already obstructed, change areas to reload the models.

**Hair or clothing stretches into long spikes.** On DX12, the plugin checks all five parts. If the local model file is valid and the fault persists, it tries to reload the affected part and checks it again. If the same combination fails after an area change, check the model, matching pieces and bone weights. [Mesh checks and recovery](发布/USER_GUIDE.en.md#mesh-checks-and-recovery).

**Why do I see Restoring or Loading?** Original equipment data can take a moment to arrive after a character appears or you change areas. The plugin continues when the data is ready. Distant meshes may also lack a recent visibility result.

**Why don't I see the outfit from a screenshot?** The download contains the manager and its supporting files. Install the outfit mod separately and check its armor set, model type and parts. The plugin respects the game's helmet visibility setting.

**How do I upgrade or uninstall?** Close the game. Keep `rules.txt`, `theme.txt` and `language.txt` in `nativePC/plugins/WorldMakeover` when upgrading. To uninstall, remove `nativePC/plugins/WorldMakeover.dll` and, if present, the plugin's `AsteraLoader/plugins/world_makeover_frame` folder. You can clear `nativePC/plugins/WorldMakeover/cache` while the game is closed.

## For mod authors

- **Match presets to the actual parts.** A Direwolf+ set with a Thermae waist reads `pl106_0000.wdp` for the waist and `pl105_0000.wdp` for the other four parts. Put presets in `nativePC/plugins/WorldDiff/Presets`. WorldDiff handles transformations and conditional changes.
- **Document parts that must stay together.** Some mods store the face in the arms or the hair in the body. Others use placeholders. If a mixed outfit has gaps, try the body and arms from the same set first.
- **Test custom bone chains in motion.** NPCs use the outfit's skeleton and physics data. Check the weights, CTC and CCL files, then watch the character idle, turn and speak.
- **Include the matching head visibility file.** Ship the correct `.evhl` and check for leftover files when replacing a mod in the same armor slot.

## What's new in 1.2.1

**Follow game** now restores your original outfit at save selection, including after you return from the title screen or move to an empty slot while the outfit is loading. Click a part on the right to restore just that piece.

## What's new in 1.2.0

You can now adjust the [DX12 upload heap](发布/USER_GUIDE.en.md#dx12-upload-heap). Keep the default 192 MiB or try Auto (up to 512 MiB) and restart the game. If you also use AVM, update both plugins. Both DX11 and DX12 avoid duplicate texture requests. This update also improves compatibility with visibility controllers and NPC physics. [Full changelog in Chinese](CHANGELOG.md).

## Credits

- [Ensicht's Wilds Makeover Project](https://github.com/Ensicht/WildsMakeoverProject) inspired the outfit controls.
- 幻化仓库 helped with early checks of layered armor data in World.
- [WorldDiff](https://github.com/moon135246/ArmorVariantManager-World), World ShapeKeySystem, [World Plugin Hub](https://github.com/moon135246/WorldPluginHub), SafetyHook, Zydis and Zycore. See [third-party notices](THIRD_PARTY_NOTICES.md) for sources and licenses.

## Development and support

[Build and test](docs/BUILD.md) · [Architecture](docs/ARCHITECTURE.md) · [Validation and limitations](docs/VALIDATION.md) · [Report a problem](https://github.com/moon135246/WorldMakeover/issues/new/choose)

The developer notes are in Chinese. When reporting an issue, include the game and plugin versions, how you opened the panel, the target ID, armor set, affected part and steps to reproduce it. Remove player names, account details and chat messages.

Created by 明月别枝(moon). Original code and documentation are licensed under [GPL-3.0-only](LICENSE). See the [license scope](LICENSE_STATUS.md).
