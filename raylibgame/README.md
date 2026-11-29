# Geeked Criminals

A first-person C/Raylib city game prototype. New worlds are generated as
768-by-768 block regions, four times the area of the previous map. They contain
the main city, nine small towns, a roughly 41-block-wide river with four-block
deep translucent water, bridges, extended highways, covered tunnels, and
roads connecting the towns and their storefronts. Players sink slowly through
the water to its carved riverbed; vehicles turn to face their direction of
travel and stay pointed that way when parked. The map also has sidewalks,
crosswalks, parks, varied buildings, skyscrapers, moving pedestrians, and
traffic. New worlds include a school with four classes, a small single-story
home, and The Plug, who sells the rooftop key, yarts, and other wares.
New-world shops are distinct, single-story storefronts; older saves keep their
original layouts and generator versions.

## Build and run on Linux Mint

The prebuilt game and its Raylib shared library are both in `build/`. Keep the
whole `raylibgame` folder together when sharing it; no build step is needed to
run the prebuilt game:

```sh
cd build
./geeked-criminals
```

To build from source instead, run `make` from the project folder. On Linux
Mint, the computer needs the X11/OpenGL and audio runtime libraries. If startup
reports missing system libraries, install them with:

```sh
sudo apt update
sudo apt install libx11-6 libxrandr2 libxinerama1 libxcursor1 libxi6 \
  libxext6 libxrender1 libxfixes3 libx11-xcb1 libxcb1 libgl1 libasound2
```

Building from source also requires GCC or another C compiler and `make`. If
these are missing:

```sh
sudo apt install build-essential
```

If startup still reports a missing library, run
`ldd build/geeked-criminals | grep "not found"` from the project folder; each
reported system library needs its matching Linux Mint runtime package.

## Discord Rich Presence

The game can publish its current screen and world seed to Discord Rich
Presence. Create a Discord application in the Developer Portal, enable
Activity Status in Discord, then launch the game with that application's
numeric ID:

```sh
cd build
GEEKED_CRIMINALS_DISCORD_CLIENT_ID=YOUR_APPLICATION_ID ./geeked-criminals
```

Discord must be running on the same computer. Without the application ID, the
game runs normally and Rich Presence stays disabled.

## Controls and city systems

- **W / A / S / D:** move; A and D move left and right.
- **Mouse:** look around.
- **Space:** jump.
- **Left Control:** crouch and move more slowly (rebindable in Settings).
- **Controller:** left stick moves, right stick looks, **A** jumps, **LB**
  crouches, **X** interacts/selects, **B** punches, **Y** opens the map,
  **RB** uses food, and **Start** returns to the menu. Use the left stick to
  move the menu pointer and **A** to click; D-pad navigates lists.
- **E:** open a shop menu from inside the store, use an elevator or home bed,
  exit a car, or enter a nearby parked ride, or open your inventory when nothing
  is nearby. Exited rides remain parked where you left them.
- **F:** punch or swing an owned bat; cash registers can be robbed.
- **H:** eat carried food to restore health.
- **C:** open the phone map, with your position, shops, and The Plug.
- **B** while on the map: open BlackChat*. Message The Plug to meet at your
  current location; he arrives after one in-game hour and can sell you items.
- **F2:** open the admin terminal and enter the configured admin password.
  Commands: `money give/remove <amount>`, `speed increase/decrease <amount>`
  (`increate` is also accepted), `time set <hour 0-23.99>`, and
  `weather set rain/sunny`, or `teleport home`. Speed changes are bounded and
  apply to movement.
- **Left mouse:** hold an equipped yart to inhale; release to blow a smoke cloud.
- **G:** open or close the quest menu; accept the next unlocked quest with
  **Enter**. While a quest is active, use the on-screen **Skip this quest**
  button to abandon it without receiving its reward; the next quest unlocks
  after the usual 30-second delay.
- **Escape:** save and return to the main menu.
- **U** or the inventory button: unequip your yart.

The inventory has ten slots. Food and first-aid kits restore health, bats deal
40–50 damage, $25 knuckle busters deal 15–20, a $35 pipe wrench deals 20–27,
and a $60 pocket knife deals 25–35; unarmed punches deal 5–10 damage. Punches
and melee swings have a brief first-person animation. Yart and powder effects
bring dense, vivid hallucinations, shifting screen colors, and a rolling camera;
yart effects smoothly fade as they expire. The Plug also sells a fictional
powder item that creates realistic-looking, non-colliding apparitions for four
in-game hours. Yart inhaling is capped at ten seconds, and frequent use causes
coughing. Shop menus list every item and its price before purchase.

Each new world starts with **$100**, 100 health, a home, and a short tutorial.
After the tutorial, the flashing **G - Open quest menu** hint points to your
first objective. Forty-eight sequential quests reward **$10–$300**, with a 30-second
cooldown between completing or skipping a quest and accepting the next one.
All melee
weapons count toward the weapon objective. Food heals, traffic collisions
deal 60 damage, death costs 10% of your money, and arrest costs 25% and returns
you home. Crime witnesses give 3.5 seconds to leave their sight before the
police are called; police then take additional time to arrive, and give up
after a 45-second active chase. A $100 key from
The Plug unlocks doors after hours and rooftop doors. New skyscrapers have
roof-access stairs that continue through a roof hatch; elevators in tall
buildings provide quick travel. Doors animate as they open and close; walking
and pedestrians have subtle stride animations.
Stores close between 9 PM and 11 PM. Use **E** at home after 8 PM to sleep.

On alternating days, attend school from 8 AM to noon and complete Math,
Science, History, and English in order. The teacher periodically looks away,
giving you a chance to sneak out; the HUD shows class progress and nearby
interactions. If you have not arrived by 9 AM, you are sent to school.

Metro Motors sells four cars ($1,000-$10,000), three e-scooters ($250-$750),
and three skateboards ($50-$100). All rides have been sped up. The luxury car
reaches 34 world units per second, roughly the combined speed of four average
traffic cars. Owned rides are saved, can be selected again at the dealership,
and have different speeds and simple models.

Yarts have three strength tiers; inhaling is capped at ten seconds, when the
display says **BLINKER**, and frequent use causes coughing.

The city clock remains visible and advances at one in-game minute per real
second. Clouds drift slowly across the sky, with counts ranging from 40 on Low
to 120 on High graphics. Police only respond to trespassing when you
step onto the exposed surface of an accessible skyscraper roof, not while on
an upper floor or in the roof-access stair opening. The city uses a softer,
lower-contrast palette with block-shaped trees and clouds. **Settings** offers
Low, Balanced, and High graphics; Low keeps the simple gray block appearance
for lower-end systems. Settings save automatically, and the optional
FPS/statistics overlay is off by default.

Furniture, counters, benches, and other solid props block movement below their
tops and can be stood on without dropping into them. The larger city contains
48 pedestrians and 32 cars. Rendering culls off-screen
32-by-32 regions and uses mipmapped textures for lower detail at distance.
Building interiors are drawn only while inside;
multi-story floors have continuous slabs, and beds, registers, trees, benches,
and other props use purpose-built geometry. Textured building signs are fixed
to the facade with readable lettering.

Footsteps use randomized pitch, with procedural ambient rain, passing-car,
action, cough, and police-siren sounds.

Worlds save automatically every 30 seconds, when returning to the menu, and on
exit. Inventory is saved with the world. Use **Load World** to open or delete
saved worlds, or **Continue World** to resume the latest one. New world
generation does not alter existing saves. Returning to a world resumes the
last saved player position and facing direction.
Run the generation, save-compatibility, and settings tests with:

```sh
make test
```
