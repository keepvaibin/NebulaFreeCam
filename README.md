# Nebula Free Cam

This is a free 3D camera and pointerless play mod for [Nebula](https://nebula.keepvaibin.com/) 2.0.1+ (Super Mario
Galaxy). You can turn the camera however you want on every planet, and you don't need a pointer for Star Bits, Pull Stars,
Sling Pods, bubbles or cannons anymore.

It works with a controller, mouse and keyboard, touch, gyro and a Wii Remote.

## Install

1. Download `nebula-free-cam-1.0.1.luma` from the
   [Releases page](https://github.com/keepvaibin/NebulaFreeCam/releases).
2. Drag it onto the Nebula window.
3. Go to Settings > Mods and turn on Nebula Free Cam.
4. Hit Apply and restart the game.

## Controls

| | Controller | Mouse and keyboard | Touch |
|---|---|---|---|
| Look around | Right stick | Mouse | Drag any empty part of the screen |
| Zoom | Press the right stick | Scroll, or click the middle mouse button | Tap C twice |

Everything else uses your normal game buttons, so if you've changed your bindings they still apply:

| | |
|---|---|
| First person | D-Pad Up. Press D-Pad Down or A to go back. |
| Pull Stars | Look toward one and press A. Press Z or spin to let go. |
| Sling Pods and webs | Hold A, aim with the stick or WASD, then let go. |
| Bubbles | Steer with the stick or WASD. Hold A to blow harder. |
| Cannons | Aim with either stick, the mouse or your finger, then press A. |
| Star Bits | Press B to throw at whatever you're looking at. Hold it to feed a Hungry Luma. |

Star Bits near you also fly over on their own, so you don't have to pick them up by hand.

## Recentering

There's a button (C / ZR) that puts the camera back behind you. It's off by default. If you want it, turn on *Recenter
Button* in the mod's settings.

## Single-Stick / No Right-Stick modes

If you're on a Wii Remote and Nunchuk, or you just don't have a right stick, pick one of these in the settings:

- **Hold C + Stick:** hold C and use the stick to look around.
- **D-Pad Orbit:** Left and Right turn the camera and Down zooms. Hold C and press Up or Down to look up or down.
- **Gyro Orbit:** turn the controller to turn the camera. Hold C while you move your hands back to a comfortable spot.

Pressing C twice zooms in all three.

## Settings

Everything is in Settings > Mods > Nebula Free Cam.

- **Camera:** sensitivity for mouse, controller and touch, inverted axes, how much the camera follows you, and what happens
  with the game's fixed cameras.
- **Zoom & Controls:** Close, Normal or Far, the Single-Stick modes, and the zoom and recenter buttons.
- **Magnetic Star Bits:** how Star Bits come to you and from how far, or turn it off.
- **Interactions:** how you aim and use Pull Stars, Sling Pods, bubbles, cannons and Star Bits. If you liked the original
  pointer controls, set any of them to *Classic Cursor*. You can mix and match.
- **Picture:** motion blur. It's off by default since it uses more GPU power, and Reduce Motion always keeps it off.

## Good to know

- The game still controls the camera in cutscenes, conversations, races, 2D sections and rooms that are filmed from one
  spot.
- Some open areas have a fixed camera too, like the start of the Star Festival. The game's camera move plays until you look
  around, and then you're in control. If you'd rather keep the original camera there, turn off *Take Over Fixed Cameras*.
- If something solid gets between you and the camera, the camera jumps to your side of it. You'll mostly see this on Far.
- If you back into a wall with a ceiling right above you, Mario can disappear for a moment because there's no room left for
  the camera.
- *Blur Moving Objects* needs temporal upscaling (FSR or DLSS) turned on in Graphics.
- Motion blur doesn't work on Mac.
- It works alongside other mods, including Super Mii Galaxy.

## Building from source

You'll need [LumaLink](https://github.com/keepvaibin/lumalink). The mod is plain C and lives in `nebula-free-cam/`.

```
lumalink build nebula-free-cam
lumalink check nebula-free-cam
lumalink pack nebula-free-cam
```

The tests run the actual game, so you need Nebula installed with your own copy of the game:

```
lumalink test --bin <Nebula>/versions/2.0.1 --game <Nebula>/content/game.pak nebula-free-cam
```

GitHub Actions also builds every push for Windows, Linux, macOS and Android.

## Support & Community

Nebula Free Cam is completely free and open source, and there will never be a paywall. If you like it and want to chip in,
you can leave a tip here: **[Support keepvaibin](https://keepvaibin.com/donate)**. It's always optional, and it helps with
dev costs and getting hardware to test on.

If you need help or just want to talk about the mod, join the **[Nebula Discord](https://discord.gg/2fJEdhAw2f)**. You can
get Nebula itself at **[nebula.keepvaibin.com](https://nebula.keepvaibin.com/)**. If you find a bug, please
[open an issue](https://github.com/keepvaibin/NebulaFreeCam/issues) and tell me which galaxy you were in.

## License

Nebula Free Cam is licensed under [GPL-3.0](LICENSE).

This is a fan project. It isn't affiliated with or endorsed by Nintendo, and it doesn't include any game files.
