# My Vehicle display prototypes

These twelve XML files describe **six proposed menu entries in two languages**. They are test inputs, with one root per independent app. The English and Russian files are alternatives. They have no registered connector, platform binary, signed package or deployment procedure. Keep them on the development computer.

| Display | English | Russian |
| --- | --- | --- |
| Waze HUD | [Waze HUD](en/waze.xml) | [Waze HUD](ru/waze.xml) |
| Map slot | [bootmod3 maps](en/map.xml) | [Карты bootmod3](ru/map.xml) |
| Flap mode | [Exhaust flap](en/flap.xml) | [Заслонка выхлопа](ru/flap.xml) |
| Sound | [Active Sound](en/sound.xml) | [Active Sound](ru/sound.xml) |
| Burble | [Burble](en/burble.xml) | [Прострелы](ru/burble.xml) |
| Engine report | [Engine codes](en/codes.xml) | [Ошибки двигателя](ru/codes.xml) |

Edit [the generator](../../tools/menu_descriptors.py) and run `python3 -I -B tools/menu_descriptors.py --write` to regenerate the twelve files and [route table](../../src/f15_vehicle_routes.h) together. Run `make check-vehicle` to compare them and `make cockpit` to refresh the browser build. Review the [user experience and open questions](../../docs/MY_VEHICLE.md) before changing any route.
