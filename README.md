# EquipmentStatExtension


Kenshiの装備に、通常のForgotten Construction Set（FCS）では設定できない能力値・スキル補正を追加するRE_Kenshiプラグインです。たとえば、防具に筋力補正を付けたり、武器に隠密や暗殺の補正を設定したりできます。

### 装備補正

- 武器、防具、バックパック、義肢、ベルトスロットアイテムに対応します。
- 各ステータスには倍率（`mult`）と固定値（`bonus`）を設定できます。複数の装備が同じステータスを補正する場合は、倍率を掛け合わせ、固定値を合計します。倍率を適用してから固定値を加えます。
例として、筋力が20のキャラクターが `ese strength mult = 1.2`、`ese strength bonus = -2` の装備を使うと、筋力は **20 × 1.2 − 2 = 22** になります。

### 表示設定（v0.0.153）

ゲーム内の「オプション」→「ESE」で、次の2項目を個別に切り替えられます。初期設定は両方ともオンです。

- **(ESE)を表示する** — オフにすると、装備や能力値の説明から補正名の末尾に付く `(ESE)` を非表示にします。
- **ESE独自の文字色を使用する** — オフにすると、現在のゲームUIの配色を使います。色を取得できない場合はESEの従来色を使います。

設定は `EquipmentStatExtension.dll` と同じフォルダーの `ese_settings.json` に保存されます。起動時にこのファイルがなければ、旧保存先の `%LOCALAPPDATA%\EquipmentStatExtension\ese_settings.json` から設定を引き継ぎます。旧ファイルは変更しません。どちらもなければ初期値で作成します。

変更後はマウスを一度外して説明を再表示してください。補正値や計算方法は変わりません。

v0.0.153では、共通のタブ追加処理を採用しました。対応プラグインのタブは、認識できたMODタブの手前に優先順位順で並びます。AFRと併用した場合はESEが先に表示されます。共通処理はDLLに組み込まれており、追加の前提MODは不要です。

v0.0.152では、ESEタブを一度選ぶまで他のタブにESEの設定項目が重なることがある問題を修正しました。

v0.0.151では、同じ説明欄を再処理したときに補正行が重複する問題を修正しました。同名のバニラ補正とESE補正はそれぞれ表示されます。

### 導入とFCSでの設定

1. KenshiにRE_Kenshiを導入し、Steam WorkshopでEquipmentStatExtensionをサブスクライブして有効にします。自作装備を設定する場合は、その装備を含むMODもFCSで開きます。
2. ESEの項目を編集するには、FCS Extendedを使うか、配布版に同梱されている `fcs.def` を `forgotten construction set.exe` と同じフォルダに置きます。置き換える前に元の `fcs.def` をバックアップしてください。
3. 装備レコードを開き、ESEの `bonus` と `mult` を設定します。既存の装備で項目が見つからない場合は、右上の `...` → `Add Missing Fields` を選びます。

設定を試すには、同梱のテスト用ゲームスタートを使えます。

### ソースと開発環境

`EquipmentStatExtension.cpp`、`EquipmentStatExtension.vcxproj`、`EseOptionsAdapter.inl` を同じフォルダに置き、その直下に `Common/LoluOptionsTab.h` を配置します。

1. MSBuild、Windows 10 SDK、Visual C++ 2010 の x64 ツールセット（`v100`）を用意します。
2. KenshiLib v0.5.0（コミット `11cd65d`）のヘッダーと対応するx64ライブラリ、Boost 1.60.0のヘッダーを用意します。`KENSHILIB` には `Include` と `Libraries` の親フォルダ、`BOOST_ROOT` には `boost` フォルダの親フォルダを指定します。
3. Developer Command Prompt でプロジェクトのフォルダを開き、下の2つのパスを自分の環境に置き換えて実行します。

```cmd
set "KENSHILIB=C:\path\to\KenshiLib"
set "BOOST_ROOT=C:\path\to\boost_1_60_0"
msbuild EquipmentStatExtension.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64
```

プロジェクトが `OgreConfig.h` を探し、`BOOST_ALL_NO_LIB` を設定して、KenshiLib・Ogre・MyGUIのライブラリをリンクします。`/p:KenshiLibRoot` と `/p:BoostRoot` でパスを指定することもできます。ビルド結果の `EquipmentStatExtension.dll` をゲーム内で読み込むにはRE_Kenshiが必要です。
不具合を報告する際は、ESEとRE_Kenshiのバージョン、装備に設定した値、再現手順を添えてください。


## English

It is a RE_Kenshi plugin that adds equipment modifiers for attributes and skills that the standard Forgotten Construction Set (FCS) cannot configure. For example, you can add Strength modifiers to armour or Stealth and Assassination modifiers to weapons.

### Equipment modifiers

- Supports weapons, armour, backpacks, Robotic limbs, and belt-slot items.
- Each stat can have a multiplier (`mult`) and a flat modifier (`bonus`). When multiple equipped items modify the same stat, their multipliers are multiplied together and their flat modifiers are added together. The combined multiplier is applied before the flat total is added.

For example, a character with 20 Strength who equips an item with `ese strength mult = 1.2` and `ese strength bonus = -2` ends up with **20 × 1.2 − 2 = 22** Strength.

### Display settings (v0.0.153)

Open **Options → ESE** in the game. Both options are enabled by default and can be changed independently.

- **Show (ESE) Label** — Turn this off to hide the `(ESE)` suffix in item and stat tooltips.
- **Use ESE Text Colors** — Turn this off to use the current game UI colors. ESE falls back to its own colors if the game colors are unavailable.

Settings are saved in `ese_settings.json` next to `EquipmentStatExtension.dll`. If this file is missing at startup, ESE imports your settings from `%LOCALAPPDATA%\EquipmentStatExtension\ese_settings.json` without modifying the old file. If neither file exists, ESE creates one with the default settings.

Move the pointer away and hover again to refresh the tooltip. These settings do not affect modifier values or calculations.

Version 0.0.153 uses a shared helper to place compatible tabs in priority order before the MODS tab when it is recognized. ESE appears before AFR when both use the helper. The helper is compiled into the DLL and requires no additional mod.

Version 0.0.152 fixes an issue where ESE settings could overlap other tabs until you selected the ESE tab for the first time.

Version 0.0.151 prevents duplicate modifier rows when the same tooltip is processed more than once. Vanilla and ESE modifiers with the same name still appear separately.

### Installation and FCS setup

1. Install RE_Kenshi, then subscribe to and enable EquipmentStatExtension from the Steam Workshop. To edit your own equipment, open the mod that contains it in FCS.
2. To edit ESE fields, use FCS Extended or place the supplied `fcs.def` in the same folder as `forgotten construction set.exe`. Back up your original `fcs.def` before replacing it.
3. Open an equipment record and set its ESE `bonus` and `mult` fields. If the fields are missing from an existing item, open the `...` menu in the upper right and select `Add Missing Fields`.

The Workshop version includes a test game start you can use to try the modifiers.

### Source and development environment

Keep `EquipmentStatExtension.cpp`, `EquipmentStatExtension.vcxproj` and `EseOptionsAdapter.inl` together, with `Common/LoluOptionsTab.h` under that directory.

1. Set up MSBuild, the Windows 10 SDK, and the Visual C++ 2010 x64 toolset (`v100`). 
2. Obtain the KenshiLib v0.5.0 headers (commit `11cd65d`), its matching x64 libraries, and the Boost 1.60.0 headers. Set `KENSHILIB` to the parent of `Include` and `Libraries`, and `BOOST_ROOT` to the parent of the `boost` header directory.
3. Open a Developer Command Prompt in the project directory. Replace the two paths below with your local dependency paths and run the commands.

```cmd
set "KENSHILIB=C:\path\to\KenshiLib"
set "BOOST_ROOT=C:\path\to\boost_1_60_0"
msbuild EquipmentStatExtension.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64
```

The project finds `OgreConfig.h`, defines `BOOST_ALL_NO_LIB`, and links the KenshiLib, Ogre, and MyGUI libraries. You can also pass the paths via `/p:KenshiLibRoot` and `/p:BoostRoot`. RE_Kenshi is required to load the resulting `EquipmentStatExtension.dll` in-game.
When reporting a bug, please include the ESE and RE_Kenshi versions, the modifier values you set on the item, and steps to reproduce it.

### Credits

The ESE options tab and game color lookup reference [KenshiExtensionPlugin](https://github.com/Lucius64/KenshiExtensionPlugin/tree/08bb145c9b360bbfd2117c57b9104c5d2c18624e) by Lucius (GPLv3), specifically `kep-core/src/config_manager.cpp`, `KenshiExtensionPlugin/src/Settings.cpp` and `kep-core/src/kep.cpp`. ESE handles its own settings and does not require KEP.
