# RetroDream

![](https://github.com/Cpasjuste/retrodream/raw/master/data/res/screen1.png)

#### What is RetroDream ?

[RetroDream](https://github.com/Cpasjuste/retrodream) is a file manager and game loader for the sega dreamcast gaming console. It can browse hard drive (g1-ide, g1-ata) and sdcard for your games, and more capabilities are to come. 
It's an alternative to the popular [DreamShell](https://github.com/DC-SWAT/DreamShell) application.


#### How does it works ?

For simplicity and interoperability, [RetroDream](https://github.com/Cpasjuste/retrodream) use [DreamShell](https://github.com/DC-SWAT/DreamShell) loaders, presets and preview images.
You must have [DreamShell](https://github.com/DC-SWAT/DreamShell) installed either on your hard drive ("/ide/DS") or sdcard ("/sd/DS") so it can find your loaders, presets and preview images.
Next you'll have to copy the [RetroDream](https://github.com/Cpasjuste/retrodream) binary either on your hard drive or sdcard and load it with [DreamShell](https://github.com/DC-SWAT/DreamShell), or simply replace the [DreamShell](https://github.com/DC-SWAT/DreamShell) binary ("DS/DS_CORE.BIN") with the [RetroDream](https://github.com/Cpasjuste/retrodream) one.

A [custom bios](https://github.com/Cpasjuste/dreamboot) is in the work to be able to easily select or configure which binary to boot at startup.

A basic configuration file is created in the "RD" direction on either your hard drive or sdcard, with basic settings for now.

#### Game options (presets) ?

Game options (X button on a game) are stored as [DreamShell](https://github.com/DC-SWAT/DreamShell) ISO Loader presets, in "DS/home/appdata/iso_loader/presets", so both [RetroDream](https://github.com/Cpasjuste/retrodream) and [DreamShell](https://github.com/DC-SWAT/DreamShell) use the same settings for a game.
When a game has no preset, the [DreamShell](https://github.com/DC-SWAT/DreamShell) built-in presets are used, or its default settings.
Presets from older versions ("DS/apps/iso_loader/presets") are not used anymore, copy them manually to the new location if needed.

#### Skins ?

The skin can be selected in the options menu (START): highlight "SKIN", choose a skin with LEFT/RIGHT and press A to apply it.
Two skins are available: "DEFAULT" and "NEON" (a dark synthwave theme).

Each skin is described by a configuration file in the "RD/skins" directory (layout, colors and effects), which you can edit to tweak a skin.
To create your own skin, copy a skin file to a new name (for example "RD/skins/my_skin.cfg"): it will appear as "MY SKIN" in the options menu.
Skin images (background, logo and buttons) are searched in "RD/skins/my_skin/" first, then in the built-in skin images.

A complete and ready to use package, including [DreamShell](https://github.com/DC-SWAT/DreamShell), [RetroDream](https://github.com/Cpasjuste/retrodream), loaders, presets and preview images is located [here](https://dragoncity17.wordpress.com/2020/02/04/sega-dreamcast-retrodream/), thanks to [DragonCity](http://dragoncity17.wordpress.com)

#### Greetings ?

A big thanks to @DC-SWAT for all is work on [DreamShell](https://github.com/DC-SWAT/DreamShell), and making it sources public. A lot of inspiration, ideas and code was take from [DreamShell](https://github.com/DC-SWAT/DreamShell). 
All my projects are open sources, i like to share, and i like to see people sharing. Thanks mate.

Another big thanks to [DragonCity](http://dragoncity17.wordpress.com) for all the ideas and testing, it was really helpful.
