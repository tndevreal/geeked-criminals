# Geeked Criminals

A first-person C/Raylib city game prototype. New worlds are generated as
288-by-288 block cities with roads, sidewalks, crosswalks, parks, varied
buildings, skyscrapers, shops, moving pedestrians, and traffic. New worlds also
include a school with four classes, a small single-story home, and a park dealer
who sells the rooftop key and tiered yarts. New-world shops are distinct,
single-story storefronts; older saves keep their original layout.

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

## Controls and city systems

- **W / A / S / D:** move; A and D move left and right.
- **Mouse:** look around.
- **Space:** jump.
- **Left Control:** crouch and move more slowly (rebindable in Settings).
- **E:** open a nearby shop menu, use an elevator or home bed, exit a car, or
  open your inventory when nothing is nearby.
- **F:** punch or swing an owned bat; cash registers can be robbed.
- **H:** eat carried food to restore health.
- **C:** open the phone map, with your position, shops, and the park dealer.
- **B** while on the map: open BlackChat*. Message the sketchy dealer to meet
  at your current location; he arrives after one in-game hour.
- **F2:** open the admin terminal and enter the configured admin password.
  Commands: `money give/remove <amount>`, `speed increase/decrease <amount>`
  (`increate` is also accepted), `time set <hour 0-23.99>`, and
  `weather set rain/sunny`, or `teleport home`. Speed changes are bounded and
  apply to movement.
- **Left mouse:** hold an equipped yart to inhale; release to blow a smoke cloud.
- **G:** open or close the quest menu; accept the next unlocked quest with
  **Enter**.
- **Escape:** save and return to the main menu.
- **U** or the inventory button: unequip your yart.

The inventory has ten slots. Food and first-aid kits restore health, bats deal
40–50 damage, and unarmed punches deal 5–10 damage. Yart tiers have different
visual effects and prices; inhaling is capped at ten seconds, and frequent use
causes coughing. Shop menus list every item and its price before purchase.

Each new world starts with **$100**, 100 health, a home, and a short tutorial.
After the tutorial, the flashing **G - Open quest menu** hint points to your
first objective. Twenty-eight sequential quests reward **$10–$100**. Food heals, traffic collisions
deal 60 damage, death costs 10% of your money, and arrest costs 25% and returns
you home. Crime witnesses give 3.5 seconds to leave their sight before the
police are called; police then take additional time to arrive. A $100 key from
the park dealer unlocks doors after hours and rooftop doors. Buildings with
multiple floors have stairs; elevators in tall buildings provide quick travel.
Stores close between 9 PM and 11 PM. Use **E** at home after 8 PM to sleep.

On alternating days, attend school from 8 AM to noon and complete Math,
Science, History, and English in order. The teacher periodically looks away,
giving you a chance to sneak out; the HUD shows class progress and nearby
interactions. If you have not arrived by 9 AM, you are sent to school.

Metro Motors sells four cars ($1,000-$10,000), three e-scooters ($250-$750),
and three skateboards ($50-$100). Owned rides are saved, can be selected again
at the dealership, and have different speeds and simple models.

Yarts have three strength tiers; inhaling is capped at ten seconds, when the
display says **BLINKER**, and frequent use causes coughing.

The city clock remains visible and advances at one in-game minute per real
second. Clouds, daylight, and weather vary over time. **Settings** offers Low,
Balanced, and High graphics; Low keeps the simple gray block appearance for
lower-end systems. Settings save automatically, and the optional FPS/statistics
overlay is off by default.

The larger city contains 48 pedestrians and 32 cars. Rendering culls off-screen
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
generation does not alter existing saves.
Run the generation, save-compatibility, and settings tests with:

```sh
make test
```
