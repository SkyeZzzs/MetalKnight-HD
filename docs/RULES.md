# Speed and damage rules

These rules were measured in the running original program (56 machine designs, 26 weapon and armour pairs, all buildings). The tables at the end come from the data of the game. They describe the original game; the only change in DarkFront HD is the pace of movement at the end of the first section.

## Movement

A design has a carrying capacity (`cap`), a load (sum of the parts), a power figure and a smallest and largest speed given by its legs. All divisions round down:

```
speed = ((cap - load) * (max - min) * power) / need / cap + min      (at least 1)
```

- Speed is counted in map pixels per game step. A cell is 32 pixels wide.
- The options menu has three game speeds. The next step is made when more than 45, 30 or 15 ms have passed (slow, medium, fast). Fast is the preset and gives about 60 steps a second. This setting changes the pace of everything, also of reloading.
- A machine stops exactly in the middle of each cell, so the last step of a cell may be shorter. Steps for a straight cell: `ceil(32 / speed)`.

| Speed | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8, 9, 10 | 11, 12, 14 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Steps per straight cell | 32 | 16 | 11 | 8 | 7 | 6 | 5 | 4 | 3 |

- Diagonally the machine moves `speed * 71 / 100` pixels in each direction (at least 1).
- Flying machines do not follow cells. They fly in a straight line with `speed` pixels per step.
- Damage does not slow a machine down.

**In DarkFront HD** the walking (with the turns on the way), waiting and flying parts of the original code run in every second step (`mech-speed = 50`). Path finding, orders, reloading, aiming and shells run in every step as before. So every distance takes exactly twice as long, whatever the speed value is. This was checked for all speeds from 1 to 14, straight and diagonal, for flying machines and for a crowd of machines that block each other: 10,352 positions, no difference to the original path. See `src/rules.c`.

## Damage

Every weapon has a damage value and a piercing value. Against machines:

```
piercing >= armour :  loss = damage
piercing <  armour :  loss = damage * piercing / armour
```

- Buildings always take the full damage; their armour is not used.
- Blasts: damage and piercing are divided by `|dx| + |dy| + 1`, where dx and dy are the distance to the centre in cells. A building is hit once for each of its cells inside the blast.
- A standing target is always hit. Shells without guidance can miss a target that moves on. Beams and missiles nearly always hit.
- Range is the straight distance, rounded, plus a third of the height difference. Every weapon also has a limit for shooting uphill.
- Research levels: machine armour 3 x 20 %, radar range 3 steps, machine sight and weapon range 2 steps each.

| Example | Damage / piercing | Against armour 40 | Against armour 130 |
| --- | --- | --- | --- |
| Pricker | 160 / 90 | 160 | 110 |
| Savage (3 shells) | 60 / 50 | 60 per shell | 23 per shell |
| Assassin | 35 / 60 | 35 | 16 |
| Fury I | 15 / 15 | 5 | 1 |

## Effects of the half speed

- Damage per hit, reload time and range are the same as before (24 of 26 weapon and armour pairs identical step by step; the other two use a weapon whose carrier walks one cell between two shots).
- Slower targets are easier to hit. For weapons without guidance the damage to a machine that walks to and fro rose by about a quarter on average.
- Workers are machines too, so money comes in more slowly.

## Parts

### Legs

| Side | Legs | Capacity | Power need | Speed min–max | Armour | Hit points | Price |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Firehawks | MK-56 | 120 | 80 | 3–7 | 20 | 60 | 120 |
| Firehawks | MK-71b | 200 | 120 | 2–5 | 30 | 120 | 280 |
| Firehawks | MK-101e | 450 | 240 | 2–5 | 50 | 160 | 500 |
| Firehawks | Hard Rock, tracks (硬石) | 600 | 390 | 1–4 | 70 | 160 | 700 |
| Firehawks | Ranger, wheels (游骑兵) | 360 | 200 | 4–10 | 25 | 100 | 700 |
| Empire | Wolf (狼) | 120 | 90 | 3–7 | 20 | 80 | 120 |
| Empire | Tiger (虎) | 240 | 140 | 2–5 | 30 | 130 | 280 |
| Empire | Dragon (龙) | 450 | 200 | 2–4 | 40 | 190 | 500 |
| Empire | Huge Crab (巨蟹) | 600 | 400 | 2–5 | 55 | 190 | 700 |
| Empire | Crocodile, tracks (鳄) | 600 | 350 | 1–4 | 50 | 150 | 600 |
| Empire | Harley, bike (哈雷) | 220 | 50 | 6–8 | 15 | 100 | 400 |
| Earth | Grasshopper (草蜢) | 120 | 80 | 3–7 | 20 | 60 | 120 |
| Earth | Ostrich (鸵鸟) | 200 | 100 | 2–5 | 30 | 120 | 280 |
| Earth | Raptor, wheels (迅猛龙) | 350 | 120 | 5–7 | 25 | 110 | 600 |
| Earth | Vulture, flies (鹫) | 280 | 260 | 7–12 | 20 | 120 | 1000 |
| Earth | Phoenix, flies (不死鸟) | 350 | 320 | 7–14 | 25 | 150 | 1400 |

### Bodies

| Side | Body | Weight | Power | Armour | Hit points | Sight | Price |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Firehawks | Alpha (阿尔法) | 60 | 100 | 20 | 50 | 6 | 120 |
| Firehawks | Beta (贝塔) | 100 | 200 | 35 | 120 | 7 | 300 |
| Firehawks | Gamma (伽马) | 140 | 400 | 40 | 150 | 8 | 450 |
| Firehawks | Sigma (西格马) | 200 | 500 | 60 | 220 | 8 | 650 |
| Empire | Rattlesnake (响尾蛇) | 60 | 100 | 20 | 50 | 6 | 120 |
| Empire | Cobra (眼镜蛇) | 100 | 200 | 35 | 120 | 7 | 300 |
| Empire | Python (蟒) | 140 | 350 | 40 | 150 | 8 | 420 |
| Empire | Medusa (美杜莎) | 200 | 500 | 50 | 260 | 8 | 650 |
| Earth | Mercury (信使神) | 60 | 100 | 20 | 50 | 6 | 120 |
| Earth | Apollo (太阳神) | 80 | 280 | 35 | 140 | 7 | 300 |
| Earth | Hercules (大力神) | 100 | 400 | 50 | 180 | 9 | 800 |

### Weapons

| Weapon | Weight | Damage | Piercing | Shells per volley | Range | Reload value | Hits aircraft | Price | Used by |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Fury I (火神 I) | 20 | 15 | 15 | 1 | 1–3 | 30 | no | 100 | all |
| Fury II (火神 II) | 55 | 25 | 20 | 1 | 1–4 | 30 | no | 200 | all |
| Aculeus I (蜂刺 I) | 100 | 30 | 40 | 2 | 2–5 | 75 | yes | 600 | Firehawks, Earth |
| Aculeus II (蜂刺 II) | 200 | 30 | 40 | 4 | 2–7 | 120 | yes | 1200 | Firehawks |
| Assassin (刺客) | 100 | 35 | 60 | 1 | 2–6 | 60 | no | 350 | Empire, Earth |
| Slaughter (行刑者) | 200 | 30 | 55 | 2 | 2–6 | 80 | no | 800 | Firehawks, Empire |
| Inferno I (地狱火 I) | 100 | 65 | 20 | 1 | 2–4 | 80 | no | 400 | Firehawks, Earth |
| Inferno II (地狱火 II) | 210 | 65 | 20 | 2 | 2–5 | 90 | no | 1000 | Firehawks, Empire |
| Savage (野蛮人) | 350 | 60 | 50 | 3 | 3–8 | 90 | no | 1400 | Firehawks |
| Chains (锁链) | 140 | 25 | 40 | 6 | 1–6 | 100 | yes | 1200 | Empire, Earth |
| Waterfall (瀑布) | 200 | 15 | 45 | 12 | 1–7 | 90 | no | 1400 | Earth |
| Pricker (毒针) | 300 | 160 | 90 | 1 | 2–7 | 80 | no | 1600 | Firehawks, Empire |
| Koradji (巫师) | 400 | 150 | 80 | 1 | 3–9 | 150 | no | 1800 | Empire |

A design is allowed when the capacity of the legs is at least the weight of body and weapon, and the power of the body is at least the power need of the legs. Hit points and armour of legs and body are added. The amphibious hover legs that appear in some missions are not listed.
