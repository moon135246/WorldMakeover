[简体中文](使用说明.md) · **English**　|　[Back to the README](../README.en.md)

# World Makeover 1.2.1 user guide

World Makeover changes how characters look on **your screen** in Monster Hunter: World and Iceborne. Equipment stats stay the same, and other players don't need the plugin. This guide covers the Steam release 15.23.00 (421810) on 64-bit Windows.

[Installation](#installation-and-upgrades) · [English UI](#switch-languages) · [Controls](#find-a-set-and-choose-parts) · [Other hunters](#dress-one-other-hunter) · [NPC IDs](#gathering-hub-staff) · [The Handler](#the-handlers-outfits) · [Presets and status](#presets-physics-and-status) · [DX12 upload heap](#dx12-upload-heap) · [Uninstall](#configuration-and-removal)

## Installation and upgrades

1. Close the game. If you're upgrading, back up your settings and keep the existing `nativePC/plugins/WorldMakeover` folder. You can continue using your outfit rules, presets, theme and shortcuts.
2. Download [WorldMakeover-v1.2.1.zip](https://github.com/moon135246/WorldMakeover/releases/download/v1.2.1/WorldMakeover-v1.2.1.zip) from [GitHub Releases](https://github.com/moon135246/WorldMakeover/releases/tag/v1.2.1). The [SHA-256 file](https://github.com/moon135246/WorldMakeover/releases/download/v1.2.1/SHA256SUMS-v1.2.1.txt) lets you verify the ZIP.
3. Find the game folder containing `MonsterHunterWorld.exe`. Merge the folders listed below into it, replacing the old plugin files.

| Loader | Folders to copy from the ZIP |
| --- | --- |
| Stracker's Loader | `nativePC` only |
| Astera Loader 0.2.3 | Both `nativePC` and `AsteraLoader`. Enable `stracker_compat` in the loader. |

The main plugin is `nativePC/plugins/WorldMakeover.dll`. **If you use Astera**, also check that `AsteraLoader/plugins/world_makeover_frame/world_makeover_frame.dll` came from the same release. This adapter supplies frame updates for NPCs. If it is missing or fails to connect, NPC outfit changes pause. Update both files and restart the game.

The ZIP includes the plugin, its adapter, license files and a changelog. Install your loader separately. [World Plugin Hub](https://github.com/moon135246/WorldPluginHub), [WorldDiff](https://github.com/moon135246/ArmorVariantManager-World), [World ShapeKeySystem](https://github.com/moon135246/ShapeKeySystem-World) and custom outfit mods are optional. You can change outfits without any of them.

## Open World Makeover

| Setup | How to open the panel |
| --- | --- |
| World Plugin Hub 1.0.4, 1.0.3, 1.0.0 or 0.4.0 | Press **Home** or **F9** and select **World Makeover**. In a Chinese directory, select **外观管理器** or **外观** in the compact sidebar. Use either enabled Hub shortcut if you changed the defaults. |
| World Plugin Hub 0.3.1 | Press **F10** and select **外观管理器**. You can reassign the key in Hub settings. |
| No Hub, or the plugin hasn't registered with it | Bring the game to the foreground and press **PgUp** to open the standalone panel. |

Once the plugin connects to the Hub, **PgUp** stops opening a separate panel. If you assigned **PgUp** to the Hub, it toggles the Hub instead. If you opened the standalone panel while the Hub was still starting, you can keep using it. Close the panel to let the plugin connect.

## Switch languages

- **Standalone** — The first launch uses Simplified Chinese. Click **English** next to the globe in the title bar. The button then reads **中文** so you can switch back. The plugin saves this choice in `nativePC/plugins/WorldMakeover/language.txt`.
- **With language support in the Hub** — Use **English** or **中文** in the Hub. The directory entry and the open page switch together. The plugin hides its own button and leaves your standalone preference intact.
- **Older Hub versions** — Use the button on the World Makeover page if the Hub has no language control.

You can search for `冰狼`, `Direwolf+` or `pl105_0000` in either language. Switching languages preserves your target, filters and list position. Set names, NPC names and Handler outfit names come from the game's text tables. Your preset names stay as you entered them.

## Light and dark themes

The panel starts in **Light**. Click **Light** or **Dark** to the right of the target selector. Wider layouts show a sun and moon. The classic dark theme uses gold borders and equipment icons. With the target menu closed, use **Tab** to reach the theme controls, then ← for **Light** or → for **Dark**.

Changing the theme preserves your target, model type, category, search, list position and selected part. The choice applies to World Makeover in both the Hub and the standalone panel. It leaves the Hub and other plugins' colors alone.

The first change creates `nativePC/plugins/WorldMakeover/theme.txt`. If you see **Theme not saved**, the selected theme still works for this session. Check that you can write to the folder and click the theme again. To reset the theme without changing outfit rules, close the game and remove only `theme.txt`.

## Find a set and choose parts

In a wide window, choose a set on the left and check the current look or hunter rules on the right. In a narrow Hub window, use **Outfit** or **Hunters** at the top right, then **Sets** to return. Collapse the Hub sidebar for more room.

| Action | Mouse or keyboard |
| --- | --- |
| Find a set | Click the search box or press **Ctrl+F**. Enter a name or a model ID. |
| Select the first result | Press **Enter** or ↓ in the search box. |
| Move through results | Use ↑ and ↓, the mouse wheel or the scrollbar. |
| Apply a full set | Click the name, model ID or any part of the row outside the part icons. |
| Apply one piece | Click the **Head**, **Body**, **Arms**, **Waist** or **Legs** icon. |
| Apply with the keyboard | Use ← and → to choose the full set or a part, then press **F**, **Enter** or **Space**. If a key toggles the Hub, use another confirm key or the mouse. |
| Close the Hub | Press **Esc**. |

Filter the list with **All**, **Installed**, **Presets** or **Shape keys** (**Keys** when space is limited). NPCs also have **Models** for standalone models. The light theme marks selected pieces with a white check on blue. The dark theme uses green dots. A gray slash means a piece is unavailable. For a partially installed mod, small diamonds mark the installed pieces.

Switching Hub pages and coming back preserves the target, model type, search, category, scroll position and narrow-window view. Restarting the game brings you back to **My hunter** and keeps your saved rules.

## Save selection and special headgear

Highlight an existing save slot to preview the full set or individual pieces assigned to **My hunter**. Choose **Follow game** to restore the entire outfit here, or click a part on the right to restore just that piece. The preview pauses on an empty slot or the title screen. If you remove the override on an empty slot, highlight your character again to see the result. The preview does not write to your save.

With **MHWI-HelmFace**, some head models attach to the face slot. World Makeover detects this automatically, so you don't need a separate rule.

## Install or replace an armor mod while playing

**To find a new mod**, let the file copy finish. Select the corresponding model type and open **Installed**. For example, you can find a new Thermae mod without first putting it on. The **Presets** and **Shape keys** filters update independently as their files arrive. Your search and filters stay active. Clear the search and check the selected model type if you don't see the set.

**To reload a mod you're wearing**, switch sets or select the full set again in World Makeover. You can also change equipment in the game or move to another area. Change areas if you want to preserve a mix of individual parts. NPCs and identified hunters sharing the changed model also refresh locally. A pinned outfit may briefly show a temporary piece while the old model unloads and the rule takes effect again.

**To confirm the change**, open **Details**. A mark in the list tells you the plugin found a file. The details show which part is actually loaded. A restart may still be necessary if another plugin holds the old resource, a virtual folder sends no change notification or you changed only textures outside the equipment folder.

## Dress one other hunter

1. Open **Target** and choose a **Hub hunter**. Use the slot, model type and original body armor to identify the person. The label changes in a quest or other area. The list includes hunters loaded into your scene, so it can include people outside your quest party.
2. Click **Direwolf+**, then the **Waist** icon in the **Thermae** row. The list marks the requested look. Check **Ready** or the count on the right to see how many pieces have loaded. Hover over a part for its original set and armor ID, the rule in effect and preset status. Larger windows show these directly.
3. To have this hunter dress like you, choose **Match me** under **Entire set**. Now select the Thermae waist again. The waist stays fixed and the other four parts follow you. You can also choose **Match me** for a single part. The plugin uses the corresponding male or female model for the target.
4. To clear a personal choice, click the part's row on the right or choose **Inherit**. To keep the hunter's own look even when a group rule applies, choose **Original**.

| Action | All hunters · Local only | One hunter |
| --- | --- | --- |
| **Inherit** | — | Follow the group setting and any future changes to it. |
| **Original** | Restore each hunter's own look wherever the group rule applies. | Keep the hunter's own piece even if the group rule changes it. |
| **Match me** | Copy your loaded full set or the selected part. | Have just this hunter follow you. |
| Choose a set or part | Apply the choice to current and future arrivals. | Pin the choice for this visit. |

Personal rules take priority. Group rules never change your own hunter. Returning the group to **Original** leaves personal overrides in place. Choose **Inherit** under **Entire set** for that person to clear them.

For a temporary try-on, edit the individual hunter. Personal rules end when that person leaves, you rejoin a Gathering Hub or change maps, or the plugin can no longer confirm the hunter's identity. The next person in the same slot inherits none of those choices. The plugin does not store player names or account details.

## Use your hunter's face and hair

Since 1.1.0, regular NPCs and other hunters use your hunter's in-game face, makeup and hair by default when you change their outfits. This also applies to existing outfit rules. They still blink, speak and turn their heads using their own animations. Only your screen changes.

| Goal | Steps |
| --- | --- |
| Let the Pub Lass keep her own face | Choose **Pub Lass npc710**, open **Details** and click the button at the bottom until it reads **Original face & hair**. |
| Set the default for other hunters | Choose **All hunters · Local only** and use the face and hair button at the top right. |
| Make an exception for one hunter | Choose that hunter and use the button at the bottom of **Details**. The **(group)** suffix means the group choice applies. |

The plugin saves choices for numbered NPCs and the group. A choice for an individual hunter expires with that visit. Restoring the original outfit also stops face and hair matching.

### When a mod includes a face or hair

- A built-in face takes priority. Turning off **My face & hair** won't force the original face to appear if the mod hides it.
- If the headpiece contains long hair and hides the original hairstyle, the character keeps the long hair and copies only your visible face. Earrings that leave the original hair visible can allow both to follow you.
- If the head disappears after you replace a mod, check the `.evhl` file beside the head model. Files with the same name can contain different visibility settings. Restore the file supplied with that mod.
- An incompatible base face or skeleton keeps its original behavior. Separate cutscene actors and the Housekeeper's outfit preview do not use your hunter's face.

## Gathering Hub staff

You can set outfits for these ten characters before entering either Gathering Hub. Each numbered rule covers the regular outfit and all five festival outfits. Festivals still rotate on the game's schedule.

| Gathering Hub | Target | NPC ID |
| --- | --- | --- |
| Astera | Hub Lass | `npc301` |
| Astera | Arena Lass | `npc302` |
| Astera | Hub Provisions | `npc303` |
| Astera | Event Manager | `npc304` |
| Seliana | Pub Event Manager | `npc708` |
| Seliana | Pub Arena Manager | `npc709` |
| Seliana | Pub Lass | `npc710` |
| Seliana | Pub Stockpiler | `npc711` |
| Seliana | Pub Resource Manager | `npc713` |
| Seliana | Pub Sailor | `npc714` |

For example, select **Pub Lass npc710**, click **Direwolf+**, then click the **Waist** icon for **Thermae**. She will keep that mix at the next festival. The Pub Arena Manager (`npc709`) and Astera's Hub Lass (`npc301`) have their own rules. Choose **Original** to see the current festival outfit again.

Choose the numbered target when you want to affect one person. A legacy **Model rule** can affect anyone sharing that body model and may stop applying when the festival changes the model. If you use other mods that replace festival outfits, restoring the game's appearance will show those mods.

World Makeover has no festival selector. The Felyne who serves meals is outside these ten targets. The Handler (`npc002`) has separate controls.

## The Handler's outfits

Choose **The Handler npc002**. Two controls appear below the target selector. The game decides which costume the Housekeeper or Gallery loads. World Makeover uses the body model actually loaded to pick the matching rule.

| Mode | How it works |
| --- | --- |
| **Shared** · **Ctrl+1** | Pick a set and individual pieces for all of the Handler's costumes. This uses her existing NPC rule. |
| **Per outfit** · **Ctrl+2** | Select a game costume from the dropdown on the right, then choose a set or pieces. Costumes without a separate rule use the shared look. |

To give her **Thermae** most of the time and **Direwolf+** only for **Cute Demoness**, choose Thermae under **Shared**. Switch to **Per outfit**, select **Cute Demoness** and click Direwolf+. Add the Thermae waist if you like. The dropdown selects the rule to edit. To change the costume the game puts on her, use the Housekeeper.

The buttons below the outfit have different effects.

| Button | Effect on the selected costume |
| --- | --- |
| **Shared** | Remove the costume's own rule and return it to the shared look. |
| **Original** | Keep the game's costume even when a shared replacement exists. |
| **Reset set** | Clear individual part changes and keep the base set. |

If you start a separate rule by changing just one piece, the plugin copies the shared outfit as it stands at that moment and saves an independent mix. Switching modes preserves all separate rules. The dropdown marks the loaded costume with **Now**, a custom rule with **Set** and a rule that keeps the original costume with **Stock**.

The Housekeeper's preview keeps all 17 costumes recognizable. Confirm the costume there, then check the replacement during normal play or an identifiable real-time cutscene. An unrecognized costume keeps the existing rule. Other NPCs sharing a body model do not inherit the Handler's costume rules.

The rules live in `rules.txt`. Back up the file before downgrading. Saving it with an older plugin can discard entries introduced in newer versions.

## Gallery cutscenes

The first Gallery page includes *Fateful Encounters*. Two similar-looking characters appear aboard the ship.

| Shot | Choose under Target |
| --- | --- |
| Holding a drink beside the red-haired hunter at the start | **Serious Handler npc026** |
| Approaching the ship's window and talking to your hunter | **The Handler npc002** |

Change the outfit before starting the scene or open the panel during playback. **Scene** means the plugin identified a cutscene actor with that ID. They may be off camera. Choose **Follow game** (or **Original** for a mixed outfit) to undo the change. Numbered rules also apply during normal play and remain in effect when you leave the Gallery.

Only identifiable real-time actors can change. The plugin does not guess identities from shared crowd models, and prerecorded video cannot change. A different height or sleeve length may affect how a character's hand lines up with a prop such as a glass.

## Crossover sets and special heads

**Ryu**, **Sakura**, **Geralt of Rivia**, **Ciri**, **Bayek**, **Leon+**, **Claire+** and **Artemis** have dedicated face models. Those models can include skin on the neck and upper chest. When you assign a special head to a hunter, World Makeover checks the head's `.evhl` settings and the visible replacement face. It hides the original skin only when the mod requests it and the replacement is ready. The original face can still supply expressions.

If the original face shows through, try the complete set first and identify the part that contains the replacement face. Some Claire+ mods put it in the arms. Keeping the head but replacing the arms can leave the character without a replacement face, so the original remains visible. Standalone face replacements and MHWI-HelmFace keep their own mounting behavior.

When another hunter matches you and you change an unrelated piece such as the waist, the plugin can keep the original face hidden for up to half a second. It must still recognize the same hunter, head and face-bearing part. Removing the override, replacing that part or losing the target ends the hold.

Some sets, including **Ryu**, supply just one character model. Selecting the full set uses the model it provides, even on a hunter of the other sex. Selecting a special head also loads its matching face and hair. If a body-only change leaves a seam, try the full set.

If an older version crashes at save selection after you picked Ryu, close the game and update World Makeover. Keep your outfit rules and save data.

## Your hunter and NPCs

- **My hunter** has its own entry. Click a part on the right to restore that piece or **Follow game** to undo all changes.
- **The Handler npc002**, **Pub Lass npc710** and **Pub Arena Manager npc709** are separate targets. A **Model rule** may affect several NPCs who share a body.
- For an NPC, choose **Female** or **Male** and click a full set first. Then replace individual pieces. Click an overridden piece again or click its row on the right to return it to the base set. **Reset set** restores the entire base set. Choose **Original** for a mixed outfit or **Follow game** for a full set to restore the NPC's in-game look. Standalone models under **Models** still work as one piece.
- To change only the Pub Lass, choose **Pub Lass npc710**, select **Female**, click **Direwolf+** and then click **Waist** in the **Thermae** row. The rule for `npc709` stays intact.

## Presets, physics and status

World Makeover looks up each part's source model in `nativePC/plugins/WorldDiff/Presets`. With a Direwolf+ set and a Thermae waist, it reads `pl106_0000.wdp` for the waist and `pl105_0000.wdp` for the other four parts. Reuse your existing WorldDiff presets. You don't need a separate NPC editing target.

Since 1.1.3, the plugin reads preset formats 150 and 151, including shape key libraries and group members. If you see **Mismatch**, check the source in **Details** and confirm that the matching model type and variant are installed. For example, a female Thermae waist needs `f_wst106_0000.mod3`. Having only `pl106_0000.wdp` leaves the preset visible in the list but unable to control the original waist, even with the full set equipped. If the model is there, compare the mod and preset versions.

### How other characters follow presets

Each WorldDiff group loads its startup default when you restart. Groups without a default keep their last working state. If a Thermae hair accessory is visible by default and you temporarily hide it, it will appear again on your hunter and matching NPCs after a restart. To keep the change, set the new preset as the default in WorldDiff.

With a WorldDiff version that supports **Parts V1**, your hunter, other hunters and dressed NPCs can share the dissolve style and duration. Configure the effect in WorldDiff. With an older interface, NPCs can still follow visibility changes when the plugin can confirm a match with a piece your hunter wears.

If you aren't wearing the same part, several characters share a resource and its source is unclear, or live data is unavailable, World Makeover uses the saved preset. In that case, changes appear after WorldDiff saves them.

### Status labels

| Label | What it tells you |
| --- | --- |
| **Preset** or **Found** | A preset file exists for the set. The target model may still need verification. |
| **Matched** | The model path and signature match the saved preset. |
| **Verifying** or **Partial** | The preset hides meshes. The plugin is waiting for recent visibility results for all or some of them. This can happen when the character is far away or out of view. |
| **Verified** | Within the last 1.25 seconds, the plugin observed a hidden result for every mesh this part should hide. In **Hidden 1/2**, two matched parts contain hide rules and one is verified. This counts visibility checks. You still need to judge the final image on screen. |
| **Unlisted** | The preset has no entry for that piece. |
| **Mismatch** | The preset format or model check failed. Check the male or female variant and the mod version. |
| **Waiting**, **Loading** or **Restoring** | The plugin is waiting for the source outfit, character identity or original equipment to stabilize. It resumes automatically. |
| **Pending**, **Fitting** or **Ready** | The update is queued, the piece is being fitted, or the requested piece has finished loading. |
| **Failed** | The resource could not load. The plugin retries at a lower frequency. |
| **N/A** | No matching model is available for this hunter. The plugin restores the original piece. |
| **Left** | The selected hunter has left. Choose a current target from the list. |

For helmets and some mixed sets, World Makeover fills in missing hide rules from saved presets. It respects the game's own visibility settings, including hidden helmets. WorldDiff still handles transformations, action conditions, height and dissolve effects. With older WorldDiff interfaces, NPCs may use a separate model cache for pieces that need hidden meshes.

### Physics and mixed outfits

Physics follows the pieces actually loaded. You don't need BS or UBS. If you already use MHWI-PartPhysics, you can keep it. Movement depends on each model's skeleton, bone weights, CTC and CCL files.

Some mods put the face or torso in the arms, the hair in the body or a single placeholder triangle in the head slot. If you see gaps, clipping or missing parts, try the body and arms from the same set first. Then change the waist and legs one at a time.

## Shape keys and the Details panel

Use **Shape keys** or **Keys** to filter the catalog. A **K** marks a part with shape key data. Hunter results use the target's model type. For NPCs, choose **Female** or **Male**. To see which data is active, select a specific character and open **Details** on the right.

| Column | What to check |
| --- | --- |
| **Model** | Compare the loaded model ID with the piece you meant to equip. |
| **Preset** | **Found** indicates a preset file. **Match** confirms the piece matches. **Absent** means the preset omits the piece. **Differs** means the model failed verification. |
| **Keys** | A compatible World ShapeKeySystem reports the current control state. The plugin checks regular NPCs and cutscene actors separately, even when they share an ID. Without facial input, it shows only equipment keys that the system confirms it can drive independently. |
| **CTC** | This tells you whether the plugin detected a physics resource. Actual motion also depends on the model, bones, animation and physics plugins. |

The filter includes dedicated faces from crossover sets. **Face keys** means the keys detected for that entry come from its dedicated face model. With a version of World ShapeKeySystem that supports face queries, you can inspect the face in a save preview, on your hunter or on a selected hunter. The face row is read-only. Use the regular five armor slots to change the outfit.

After installing or replacing a dedicated face model, wait for the files to finish copying and select the set again. The list may detect the file before the character reloads. Check the key count and control state in **Details** after the reload.

If multiple NPCs share an ID, the panel keeps the same actor selected when the list order changes. Use **Next** to cycle through them or **Switch** to choose a new actor after the original one leaves.

World ShapeKeySystem 1.0.7 introduced automatic eye calibration using the face parameters actually in effect for the save preview, your hunter and other hunters. Hunters keep their own facial animations when they borrow your face or switch back. No extra setting is needed.

## Loading large outfits

You can choose another outfit while the previous one is loading. Before fitting a piece, World Makeover checks its external material files for large textures and loads them in batches. This reduces competition between texture and mesh uploads. Your hunter, other hunters and regular NPCs use the same queue automatically.

When several characters change into different large outfits, the last few pieces may appear a little later. Let the current outfit finish loading before checking it. If one set consistently fails after an area change, check that all its files are present.

## DX12 upload heap

If large outfits sometimes load with missing textures or distorted meshes, try **Auto**. The default is **Stock 192 MiB**. DX11 adjusts preloading as models become ready and memory allows. It hides this option and keeps your DX12 selection. Both modes avoid requesting the same large texture repeatedly.

1. With DX12 active, select **Heap** next to the search box or press **Ctrl+U** in the panel.
2. Choose **Auto**, exit the game completely and start it again. Check the active capacity in the panel.
3. If performance or stability gets worse, select **Stock 192** and restart. If the game will not start, close it and move `%LOCALAPPDATA%\MHWWorldShared\UploadHeap.ini` out of that folder.

Auto can select 256, 320, 384 or 512 MiB. The game keeps its original capacity on shared-memory GPUs, when budgets are low or when device checks fail. Manual choices also require enough memory. If both plugins are installed, update both. Only 1024 MiB requires manual selection. **1024 MiB is experimental** and requires confirmation. It uses an extra 832 MiB. One test with MHWSS 1.0.2 and FSR at this setting crashed on exit. The cause is unknown. Larger heaps do not guarantee faster loading.

World Makeover and Armor Variant Manager for World 2.2.0 share this setting. Either plugin works on its own. When both are installed, only one applies the change. Removing one plugin leaves the shared setting active for the other. Avoid running a separate upload heap extension at the same time.

## Mesh checks and recovery

On DX12, automatic checks are on by default. Once equipment has settled, the plugin checks head, body, arms, waist and legs in batches, then checks again about once a minute. It covers your hunter, other hunters and NPCs with outfit overrides. It needs a local MOD3 file for comparison and a clear link between the character and the resource.

The plugin preloads local NPC outfits in batches. It looks for invalid coordinates, out-of-range indices, unusually stretched triangles and valid indices that connect vertices far apart. If repeat checks confirm a persistent problem, it tries to reload only the affected part and reads the mesh again to check the result. It handles characters sharing that model together.

A hunter may briefly show a different original piece, or an NPC's affected part may disappear for a moment. **Match me** ignores these temporary pieces. Recovery only changes your local display. It leaves the mod files and presets untouched.

If another object keeps the damaged resource in use, change areas to reload it. If one outfit fails every time, check the supplied files, required part combinations, bone weights and physics settings. Automatic recovery can address only some kinds of data damage.

## Configuration and removal

Keep these files in `nativePC/plugins/WorldMakeover` when upgrading.

| File | Contents |
| --- | --- |
| `rules.txt` | Saved rules for your hunter, the group and NPCs. Individual visiting hunters' rules are temporary. |
| `theme.txt` | The theme shared by the standalone panel and the World Makeover page in the Hub. |
| `language.txt` | The standalone language preference. The Hub stores its own selection. |

The ZIP contains no personal rules, presets, save data or outfit models. To uninstall, close the game and remove `nativePC/plugins/WorldMakeover.dll`. If you installed the Astera adapter, also remove `AsteraLoader/plugins/world_makeover_frame`. You can keep your settings and clear `nativePC/plugins/WorldMakeover/cache` while the game is closed.
