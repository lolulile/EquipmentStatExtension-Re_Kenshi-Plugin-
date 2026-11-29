# EquipmentStatExtension


Kenshiの装備に、通常のForgotten Construction Set（FCS）では設定できない能力値・スキル補正を追加するRE_Kenshiプラグインです。たとえば、防具に筋力補正を付けたり、武器に隠密や暗殺の補正を設定したりできます。

### 装備補正

- 武器、防具、バックパック、義肢、ベルトスロットアイテムに対応します。
- 各ステータスには倍率（`mult`）と固定値（`bonus`）を設定できます。複数の装備が同じステータスを補正する場合は、倍率を掛け合わせ、固定値を合計します。倍率を適用してから固定値を加えます。
例として、筋力が20のキャラクターが `ese strength mult = 1.2`、`ese strength bonus = -2` の装備を使うと、筋力は **20 × 1.2 − 2 = 22** になります。

### 導入とFCSでの設定

1. KenshiにRE_Kenshiを導入し、Steam WorkshopでEquipmentStatExtensionをサブスクライブして有効にします。自作装備を設定する場合は、その装備を含むMODもFCSで開きます。
2. ESEの項目を編集するには、FCS Extendedを使うか、配布版に同梱されている `fcs.def` を `forgotten construction set.exe` と同じフォルダに置きます。置き換える前に元の `fcs.def` をバックアップしてください。
3. 装備レコードを開き、ESEの `bonus` と `mult` を設定します。既存の装備で項目が見つからない場合は、右上の `...` → `Add Missing Fields` を選びます。

設定を試すには、同梱のテスト用ゲームスタートを使えます。

### ソースと開発環境

ソースの `EquipmentStatExtension.cpp` と `EquipmentStatExtension.vcxproj` を同じフォルダに置きます。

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

### Installation and FCS setup

1. Install RE_Kenshi, then subscribe to and enable EquipmentStatExtension from the Steam Workshop. To edit your own equipment, open the mod that contains it in FCS.
2. To edit ESE fields, use FCS Extended or place the supplied `fcs.def` in the same folder as `forgotten construction set.exe`. Back up your original `fcs.def` before replacing it.
3. Open an equipment record and set its ESE `bonus` and `mult` fields. If the fields are missing from an existing item, open the `...` menu in the upper right and select `Add Missing Fields`.

The Workshop version includes a test game start you can use to try the modifiers.

### Source and development environment

Place `EquipmentStatExtension.cpp` and `EquipmentStatExtension.vcxproj` in the same directory.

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
