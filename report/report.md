# iowq-sched-bench report

Generated: 2026-12-28T19:54:40Z  
Input root: `results`  
Raw trials loaded: 513; valid: 512; invalid: 1  
Kernels present: 6.8.0-163-generic, 7.0.0-56-generic  
Target kernel families missing or unmeasured: 6.17  
Suites present: contention, cpu-pressure, multi-ring, queue-depth, smoke
Measurement duration across loaded trials: 2–30 s (median 30 s); max repetition index: 5. Check per-suite tables for the number of independent repetitions; short validation runs are not a substitute for the configured 30 s × 5 protocol.

> **Partial report.** Not all target kernels (6.8, 6.17, 7.0) are present. Missing kernels and unavailable suites are labelled explicitly; no simulated measurements are substituted.

## Summary: IOPS and worker scheduling delay by kernel and competitor mode

| Kernel | Suite | Config | Competitor | Placement | n | IOPS median (min–max) | P99 latency µs (median) | Worker sched-delay P99 µs | Provenance |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 6.8.0-163-generic | contention | A | none | none | 5 | 314562.0 (309681.8–318313.3) | 3.46 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | B | compute / OTHER nice 0 | dedicated | 5 | 314536.5 (308423.7–317679.0) | 3.58 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | C | compute / OTHER nice 0 | shared | 5 | 170473.7 (169328.4–174376.6) | 5.12 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | D | spin / OTHER nice 0 | shared | 5 | 170162.5 (168887.9–173321.3) | 5.38 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | E | pause / OTHER nice 0 | shared | 5 | 166580.6 (114301.4–170231.7) | 5.63 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | F | yield / OTHER nice 0 | shared | 5 | 268493.3 (263940.8–273001.8) | 4.09 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | G | park / OTHER nice 0 | shared | 5 | 313870.3 (310997.2–319427.4) | 3.58 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | H | compute / OTHER nice +5 | shared | 5 | 234002.1 (228682.0–235668.0) | 4.35 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | I | compute / OTHER nice +10 | shared | 5 | 263972.5 (259970.2–266934.4) | 3.84 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | J | compute / OTHER nice +15 | shared | 5 | 279330.5 (270458.4–280413.1) | 3.84 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | K | compute / OTHER nice +19 | shared | 5 | 282240.3 (274713.9–283394.4) | 3.71 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | L | compute / BATCH nice 0 | shared | 5 | 171161.1 (166758.4–171873.2) | 5.38 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | M | compute / IDLE | shared | 5 | 284100.5 (278347.8–286089.2) | 3.84 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | contention | N | adaptive / OTHER nice 0 | shared | 5 | 9744.0 (9693.2–9807.9) | 106.50 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | dedicated-compute-d1 | compute / OTHER nice 0 | dedicated | 3 | 310507.5 (309557.1–317437.3) | 3.71 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | dedicated-compute-d16 | compute / OTHER nice 0 | dedicated | 3 | 1147741.4 (1088441.8–1179564.4) | 14.85 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | dedicated-compute-d2 | compute / OTHER nice 0 | dedicated | 3 | 583105.5 (579330.6–602552.8) | 3.84 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | dedicated-compute-d32 | compute / OTHER nice 0 | dedicated | 3 | 1124786.8 (1102581.8–1253912.9) | 30.72 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | dedicated-compute-d4 | compute / OTHER nice 0 | dedicated | 3 | 920843.9 (915262.6–940236.4) | 4.86 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | dedicated-compute-d64 | compute / OTHER nice 0 | dedicated | 3 | 1338123.8 (1243231.3–1398517.2) | 51.20 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | dedicated-compute-d8 | compute / OTHER nice 0 | dedicated | 3 | 1136152.3 (1077036.5–1190658.1) | 7.93 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-d1 | compute / OTHER nice 0 | shared | 3 | 171071.0 (167691.9–173248.2) | 5.89 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-d16 | compute / OTHER nice 0 | shared | 3 | 419610.5 (403443.4–455969.0) | 23.55 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-d2 | compute / OTHER nice 0 | shared | 3 | 299700.0 (294614.9–311401.1) | 6.91 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-d32 | compute / OTHER nice 0 | shared | 3 | 243889.4 (242030.9–244766.7) | 3276.80 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-d4 | compute / OTHER nice 0 | shared | 4 | 449709.4 (424209.6–468675.0) | 8.19 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-d64 | compute / OTHER nice 0 | shared | 4 | 327153.3 (320761.0–338153.6) | 3145.73 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-d8 | compute / OTHER nice 0 | shared | 3 | 394625.5 (346974.3–413937.4) | 15.87 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-nice19-d1 | compute / OTHER nice +19 | shared | 3 | 272226.3 (264432.1–282533.6) | 3.97 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-nice19-d16 | compute / OTHER nice +19 | shared | 3 | 862608.6 (844225.0–912337.6) | 17.41 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-nice19-d2 | compute / OTHER nice +19 | shared | 3 | 529536.9 (511849.7–534041.5) | 4.09 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-nice19-d32 | compute / OTHER nice +19 | shared | 3 | 978448.6 (916904.5–1026308.9) | 31.74 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-nice19-d4 | compute / OTHER nice +19 | shared | 3 | 839494.1 (790723.8–872202.2) | 5.12 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-nice19-d64 | compute / OTHER nice +19 | shared | 3 | 931163.4 (880910.2–932840.1) | 61.44 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-compute-nice19-d8 | compute / OTHER nice +19 | shared | 3 | 1056476.4 (1044833.8–1138266.4) | 8.70 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-park-d1 | park / OTHER nice 0 | shared | 3 | 308948.0 (308266.0–317118.1) | 3.84 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-park-d16 | park / OTHER nice 0 | shared | 3 | 1060204.4 (1042357.7–1204355.4) | 16.38 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-park-d2 | park / OTHER nice 0 | shared | 3 | 576609.5 (574729.8–590802.8) | 4.35 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-park-d32 | park / OTHER nice 0 | shared | 3 | 1263498.2 (1195093.6–1273407.1) | 27.65 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-park-d4 | park / OTHER nice 0 | shared | 3 | 932132.4 (824857.4–982645.3) | 4.86 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-park-d64 | park / OTHER nice 0 | shared | 3 | 1294562.1 (1212664.6–1460290.6) | 53.25 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-park-d8 | park / OTHER nice 0 | shared | 4 | 1068495.4 (971347.1–1176535.0) | 8.45 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-yield-d1 | yield / OTHER nice 0 | shared | 3 | 261459.0 (253777.3–267619.6) | 4.35 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-yield-d16 | yield / OTHER nice 0 | shared | 3 | 1007037.0 (957517.9–1076077.4) | 17.41 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-yield-d2 | yield / OTHER nice 0 | shared | 3 | 498328.0 (491664.2–512106.6) | 4.35 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-yield-d32 | yield / OTHER nice 0 | shared | 3 | 1105048.7 (1042279.2–1201444.1) | 30.72 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-yield-d4 | yield / OTHER nice 0 | shared | 3 | 845780.6 (773332.0–875735.9) | 5.12 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-yield-d64 | yield / OTHER nice 0 | shared | 3 | 1375728.7 (1321684.2–1397216.4) | 47.10 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | queue-depth | shared-yield-d8 | yield / OTHER nice 0 | shared | 3 | 1013309.9 (972323.6–1138332.4) | 9.21 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | smoke | forced-async-dedicated | compute / OTHER nice 0 | dedicated | 1 | 316807.4 (316807.4–316807.4) | 3.46 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | smoke | forced-async-shared | compute / OTHER nice 0 | shared | 1 | 174692.9 (174692.9–174692.9) | 4.35 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | smoke | forced-async-shared-park | park / OTHER nice 0 | shared | 1 | 319123.3 (319123.3–319123.3) | 3.46 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | smoke | forced-async-shared-yield | yield / OTHER nice 0 | shared | 1 | 271616.6 (271616.6–271616.6) | 3.97 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | smoke | sync-pread | none | none | 1 | 2684603.9 (2684603.9–2684603.9) | 0.46 | n/a (untraced) | untraced / off / batch / legacy |
| 6.8.0-163-generic | smoke | uring-ordinary | none | none | 1 | 1815172.6 (1815172.6–1815172.6) | 0.61 | n/a (untraced) | untraced / off / batch / legacy |
| 7.0.0-56-generic | contention | A | none | none | 5 | 333936.6 (319162.9–336722.0) | 3.33 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | B | compute / OTHER nice 0 | dedicated | 5 | 330803.6 (319882.2–334259.8) | 3.20 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | C | compute / OTHER nice 0 | shared | 5 | 1002.8 (1000.6–1003.2) | 1015.81 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | D | spin / OTHER nice 0 | shared | 5 | 1002.9 (995.9–1003.7) | 1015.81 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | E | pause / OTHER nice 0 | shared | 5 | 1002.6 (999.0–1005.1) | 1015.81 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | F | yield / OTHER nice 0 | shared | 5 | 292310.6 (260267.2–294316.7) | 3.71 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | G | park / OTHER nice 0 | shared | 5 | 331850.4 (319237.3–334193.5) | 3.33 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | H | compute / OTHER nice +5 | shared | 5 | 1002.7 (1000.4–1003.0) | 1015.81 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | I | compute / OTHER nice +10 | shared | 5 | 1002.5 (997.7–1003.3) | 1015.81 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | J | compute / OTHER nice +15 | shared | 5 | 1003.4 (1000.8–1003.5) | 1015.81 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | K | compute / OTHER nice +19 | shared | 5 | 1002.4 (999.0–1004.1) | 1015.81 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | L | compute / BATCH nice 0 | shared | 5 | 1002.9 (1000.5–1003.5) | 1015.81 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | M | compute / IDLE | shared | 5 | 1001.1 (1000.6–1001.5) | 1015.81 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | contention | N | adaptive / OTHER nice 0 | shared | 5 | 236524.3 (234162.0–241046.6) | 6.40 | n/a (untraced) | untraced / off / batch / e0b43e8e1a |
| 7.0.0-56-generic | cpu-pressure | dedicated-cy-b100-d100 | compute-yield / OTHER nice 0 | dedicated | 5 | 321912.8 (311232.9–327382.3) | 3.58 | n/a (untraced) | untraced / off / batch / 9da6fe1603 |
| 7.0.0-56-generic | cpu-pressure | shared-cy-b100-d0 | compute-yield / OTHER nice 0 | shared | 5 | 325309.4 (315724.8–333016.0) | 3.58 | n/a (untraced) | untraced / off / batch / 9da6fe1603 |
| 7.0.0-56-generic | cpu-pressure | shared-cy-b100-d10 | compute-yield / OTHER nice 0 | shared | 5 | 295688.4 (287516.8–306388.2) | 3.97 | n/a (untraced) | untraced / off / batch / 9da6fe1603 |
| 7.0.0-56-generic | cpu-pressure | shared-cy-b100-d100 | compute-yield / OTHER nice 0 | shared | 5 | 240649.7 (235299.5–249159.1) | 25.60 | n/a (untraced) | untraced / off / batch / 9da6fe1603 |
| 7.0.0-56-generic | cpu-pressure | shared-cy-b100-d25 | compute-yield / OTHER nice 0 | shared | 5 | 254624.9 (249001.7–262829.1) | 14.85 | n/a (untraced) | untraced / off / batch / 9da6fe1603 |
| 7.0.0-56-generic | cpu-pressure | shared-cy-b100-d50 | compute-yield / OTHER nice 0 | shared | 5 | 197399.8 (193206.2–201832.3) | 106.50 | n/a (untraced) | untraced / off / batch / 9da6fe1603 |
| 7.0.0-56-generic | cpu-pressure | shared-cy-b100-d75 | compute-yield / OTHER nice 0 | shared | 5 | 147817.8 (145987.6–149273.7) | 106.50 | n/a (untraced) | untraced / off / batch / 9da6fe1603 |
| 7.0.0-56-generic | cpu-pressure | shared-cy-b100-d90 | compute-yield / OTHER nice 0 | shared | 5 | 134938.5 (129190.1–136004.1) | 106.50 | n/a (untraced) | untraced / off / batch / 9da6fe1603 |
| 7.0.0-56-generic | queue-depth | dedicated-compute-d1 | compute / OTHER nice 0 | dedicated | 5 | 325787.4 (296204.8–330632.2) | 3.58 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | dedicated-compute-d16 | compute / OTHER nice 0 | dedicated | 5 | 1425192.5 (1390555.6–1484817.4) | 11.78 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | dedicated-compute-d2 | compute / OTHER nice 0 | dedicated | 5 | 615323.7 (545852.3–633510.0) | 3.71 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | dedicated-compute-d32 | compute / OTHER nice 0 | dedicated | 5 | 1603405.3 (1552433.0–1707190.0) | 20.48 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | dedicated-compute-d4 | compute / OTHER nice 0 | dedicated | 5 | 982540.5 (948072.7–1001515.7) | 4.61 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | dedicated-compute-d64 | compute / OTHER nice 0 | dedicated | 5 | 1766902.7 (1608624.7–1829417.3) | 36.86 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | dedicated-compute-d8 | compute / OTHER nice 0 | dedicated | 5 | 1298307.1 (1255843.0–1347589.2) | 6.91 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-d1 | compute / OTHER nice 0 | shared | 5 | 1002.0 (1001.2–1002.4) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-d16 | compute / OTHER nice 0 | shared | 5 | 16035.3 (16001.1–16053.4) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-d2 | compute / OTHER nice 0 | shared | 4 | 2003.3 (2000.1–2005.3) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-d32 | compute / OTHER nice 0 | shared | 5 | 32059.8 (32041.7–32069.4) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-d4 | compute / OTHER nice 0 | shared | 5 | 4014.0 (3994.1–4028.4) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-d64 | compute / OTHER nice 0 | shared | 5 | 64025.7 (62865.2–64108.9) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-d8 | compute / OTHER nice 0 | shared | 5 | 8008.8 (8005.9–8019.5) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-nice19-d1 | compute / OTHER nice +19 | shared | 5 | 1002.8 (1000.8–1003.5) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-nice19-d16 | compute / OTHER nice +19 | shared | 5 | 16012.9 (15984.1–16049.1) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-nice19-d2 | compute / OTHER nice +19 | shared | 5 | 2002.8 (2001.9–2006.3) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-nice19-d32 | compute / OTHER nice +19 | shared | 5 | 32037.4 (32018.2–32081.1) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-nice19-d4 | compute / OTHER nice +19 | shared | 5 | 4006.3 (4002.8–4010.5) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-nice19-d64 | compute / OTHER nice +19 | shared | 5 | 64074.8 (63904.1–64177.2) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-compute-nice19-d8 | compute / OTHER nice +19 | shared | 5 | 8017.6 (8004.8–8030.2) | 1015.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-park-d1 | park / OTHER nice 0 | shared | 5 | 330760.4 (320500.1–336065.8) | 3.33 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-park-d16 | park / OTHER nice 0 | shared | 5 | 1471434.9 (1388239.3–1486916.0) | 11.78 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-park-d2 | park / OTHER nice 0 | shared | 5 | 608429.8 (597856.6–621962.7) | 3.71 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-park-d32 | park / OTHER nice 0 | shared | 5 | 1566841.8 (1435557.9–1665714.9) | 21.50 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-park-d4 | park / OTHER nice 0 | shared | 5 | 976143.5 (949792.0–1017780.3) | 4.61 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-park-d64 | park / OTHER nice 0 | shared | 5 | 1805087.2 (1710922.2–1916300.2) | 34.81 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-park-d8 | park / OTHER nice 0 | shared | 5 | 1303956.6 (1207504.3–1318368.2) | 6.91 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-yield-d1 | yield / OTHER nice 0 | shared | 5 | 282123.9 (269984.5–294138.2) | 4.09 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-yield-d16 | yield / OTHER nice 0 | shared | 5 | 1426750.4 (1361903.0–1497667.8) | 11.78 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-yield-d2 | yield / OTHER nice 0 | shared | 5 | 555121.0 (529635.4–567641.9) | 3.84 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-yield-d32 | yield / OTHER nice 0 | shared | 5 | 1555159.8 (1545300.0–1688201.0) | 20.48 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-yield-d4 | yield / OTHER nice 0 | shared | 5 | 933048.9 (889445.0–947259.6) | 4.61 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-yield-d64 | yield / OTHER nice 0 | shared | 5 | 1726204.1 (1688460.7–1816081.0) | 38.91 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | queue-depth | shared-yield-d8 | yield / OTHER nice 0 | shared | 5 | 1392979.4 (1352666.7–1413094.6) | 6.91 | n/a (untraced) | untraced / off / batch / 8fddb6c667 |
| 7.0.0-56-generic | smoke | forced-async-dedicated | compute / OTHER nice 0 | dedicated | 1 | 324997.4 (324997.4–324997.4) | 3.46 | n/a (untraced) | untraced / off / batch / d731f2ff5e |
| 7.0.0-56-generic | smoke | forced-async-shared | compute / OTHER nice 0 | shared | 1 | 1000.1 (1000.1–1000.1) | 1015.81 | n/a (untraced) | untraced / off / batch / d731f2ff5e |
| 7.0.0-56-generic | smoke | forced-async-shared-park | park / OTHER nice 0 | shared | 1 | 324508.0 (324508.0–324508.0) | 3.33 | n/a (untraced) | untraced / off / batch / d731f2ff5e |
| 7.0.0-56-generic | smoke | forced-async-shared-yield | yield / OTHER nice 0 | shared | 1 | 288207.8 (288207.8–288207.8) | 3.71 | n/a (untraced) | untraced / off / batch / d731f2ff5e |
| 7.0.0-56-generic | smoke | sync-pread | none | none | 1 | 2878156.5 (2878156.5–2878156.5) | 0.45 | n/a (untraced) | untraced / off / batch / d731f2ff5e |
| 7.0.0-56-generic | smoke | uring-ordinary | none | none | 1 | 1832673.3 (1832673.3–1832673.3) | 0.61 | n/a (untraced) | untraced / off / batch / d731f2ff5e |

Notes: IOPS and latency are closed-loop request measurements excluding warm-up. Worker scheduling delay is populated only from correlated trace events; `n/a (untraced)` means no trace data were available and is not an estimate. Traced and untraced trials are kept separate because tracing adds overhead.

## Observations (measured)

- Kernel 6.8.0-163-generic (legacy, batch), C (shared compute OTHER nice 0): IOPS 170473.7 vs dedicated baseline B 314536.5 (-45.8% vs B); P99 amplification 1.43×; useful computation retention 61.8% of B.
- Kernel 6.8.0-163-generic (legacy, batch), D (shared spin): IOPS 170162.5 vs dedicated baseline B 314536.5 (-45.9% vs B); P99 amplification 1.50×; useful computation retention 0.0% of B.
- Kernel 6.8.0-163-generic (legacy, batch), F (shared yield): IOPS 268493.3 vs dedicated baseline B 314536.5 (-14.6% vs B); P99 amplification 1.14×; useful computation retention 0.0% of B.
- Kernel 6.8.0-163-generic (legacy, batch), G (shared park): IOPS 313870.3 vs dedicated baseline B 314536.5 (-0.2% vs B); P99 amplification 1.00×; useful computation retention 0.0% of B.
- Kernel 6.8.0-163-generic (legacy, batch), K (shared compute nice +19): IOPS 282240.3 vs dedicated baseline B 314536.5 (-10.3% vs B); P99 amplification 1.04×; useful computation retention 37.9% of B.
- Kernel 6.8.0-163-generic (legacy, batch), N (shared adaptive): IOPS 9744.0 vs dedicated baseline B 314536.5 (-96.9% vs B); P99 amplification 29.72×; useful computation retention 63.8% of B.
- Kernel 6.8.0-163-generic (legacy, batch): independent-core no-competitor reference A IOPS 314562.0 vs dedicated-control B 314536.5 (100.0% of B).
- Kernel 6.8.0-163-generic (legacy, batch): yield (F) IOPS is 1.6× shared compute C IOPS.
- Kernel 6.8.0-163-generic (legacy, batch): park (G) IOPS is 1.8× shared compute C IOPS.
- Kernel 6.8.0-163-generic (legacy, batch): nice +19 (K) IOPS is 1.7× shared compute C IOPS.
- Kernel 7.0.0-56-generic (e0b43e8e1ab6458d8ffa3adea15d4d1c, batch), C (shared compute OTHER nice 0): IOPS 1002.8 vs dedicated baseline B 330803.6 (-99.7% vs B); P99 amplification 317.54×; useful computation retention 99.7% of B.
- Kernel 7.0.0-56-generic (e0b43e8e1ab6458d8ffa3adea15d4d1c, batch), D (shared spin): IOPS 1002.9 vs dedicated baseline B 330803.6 (-99.7% vs B); P99 amplification 317.54×; useful computation retention 0.0% of B.
- Kernel 7.0.0-56-generic (e0b43e8e1ab6458d8ffa3adea15d4d1c, batch), F (shared yield): IOPS 292310.6 vs dedicated baseline B 330803.6 (-11.6% vs B); P99 amplification 1.16×; useful computation retention 0.0% of B.
- Kernel 7.0.0-56-generic (e0b43e8e1ab6458d8ffa3adea15d4d1c, batch), G (shared park): IOPS 331850.4 vs dedicated baseline B 330803.6 (+0.3% vs B); P99 amplification 1.04×; useful computation retention 0.0% of B.
- Kernel 7.0.0-56-generic (e0b43e8e1ab6458d8ffa3adea15d4d1c, batch), K (shared compute nice +19): IOPS 1002.4 vs dedicated baseline B 330803.6 (-99.7% vs B); P99 amplification 317.54×; useful computation retention 99.7% of B.
- Kernel 7.0.0-56-generic (e0b43e8e1ab6458d8ffa3adea15d4d1c, batch), N (shared adaptive): IOPS 236524.3 vs dedicated baseline B 330803.6 (-28.5% vs B); P99 amplification 2.00×; useful computation retention 27.2% of B.
- Kernel 7.0.0-56-generic (e0b43e8e1ab6458d8ffa3adea15d4d1c, batch): independent-core no-competitor reference A IOPS 333936.6 vs dedicated-control B 330803.6 (100.9% of B).
- Kernel 7.0.0-56-generic (e0b43e8e1ab6458d8ffa3adea15d4d1c, batch): yield (F) IOPS is 291.5× shared compute C IOPS.
- Kernel 7.0.0-56-generic (e0b43e8e1ab6458d8ffa3adea15d4d1c, batch): park (G) IOPS is 330.9× shared compute C IOPS.
- Kernel 7.0.0-56-generic (e0b43e8e1ab6458d8ffa3adea15d4d1c, batch): nice +19 (K) IOPS is 1.0× shared compute C IOPS.
- No trace-derived worker scheduling-delay samples are present; worker scheduling delay cannot be separated from other latency components in this report.

## Competing explanations and next controlled tests

| Observation | Interpretation to investigate |
| --- | --- |
| Throughput falls as worker runnable delay rises | CPU scheduling contention |
| Throughput falls while runnable delay stays low | Submission, execution or completion overhead |
| Yielding helps little | Yield-based stealing may leave CPU contention unresolved |
| Parking restores performance | Event-driven suspension merits a runtime prototype |
| Lower priority preserves I/O and useful computation | An opportunistic eighth worker may be viable |
| Worker turnover falls on 6.17 relative to 6.8 | Consistent with upstream worker-management improvements |
| Turnover falls while IOPS stay flat | Worker turnover may be secondary |
| Lower worker limits improve performance | Excessive pool expansion may contribute |
| Higher depth restores throughput but increases P99 | More outstanding requests may hide scheduling delays |
| Only the multi-ring suite reproduces the problem | Investigate scaling and cross-worker effects |

These are hypotheses, not causal conclusions. Attributing an effect to one upstream commit requires matched kernel builds with and without that change.

## Figures

### fig1: IOPS by competitor mode and kernel

![IOPS by competitor mode and kernel](figures/fig1_iops_by_competitor_mode.png)

Files: [`fig1_iops_by_competitor_mode.png`](figures/fig1_iops_by_competitor_mode.png), [`fig1_iops_by_competitor_mode.svg`](figures/fig1_iops_by_competitor_mode.svg)

### fig2: Throughput retention

![Throughput retention](figures/fig2_throughput_retention.png)

Files: [`fig2_throughput_retention.png`](figures/fig2_throughput_retention.png), [`fig2_throughput_retention.svg`](figures/fig2_throughput_retention.svg)

### fig3: P99 request latency

![P99 request latency](figures/fig3_p99_latency.png)

Files: [`fig3_p99_latency.png`](figures/fig3_p99_latency.png), [`fig3_p99_latency.svg`](figures/fig3_p99_latency.svg)

### fig5: Queue depth versus IOPS

![Queue depth versus IOPS](figures/fig5_queue_depth_iops.png)

Files: [`fig5_queue_depth_iops.png`](figures/fig5_queue_depth_iops.png), [`fig5_queue_depth_iops.svg`](figures/fig5_queue_depth_iops.svg)

### fig8: Useful computation versus IOPS Pareto

![Useful computation versus IOPS Pareto](figures/fig8_pareto_compute_vs_iops.png)

Files: [`fig8_pareto_compute_vs_iops.png`](figures/fig8_pareto_compute_vs_iops.png), [`fig8_pareto_compute_vs_iops.svg`](figures/fig8_pareto_compute_vs_iops.svg)

### fig10: CPU duty cycle

![CPU duty cycle](figures/fig10_cpu_duty_cycle.png)

Files: [`fig10_cpu_duty_cycle.png`](figures/fig10_cpu_duty_cycle.png), [`fig10_cpu_duty_cycle.svg`](figures/fig10_cpu_duty_cycle.svg)

### Omitted plots / missing data

- fig4 (Worker scheduling-delay CCDF): No worker scheduling-delay trace histograms (tracing unavailable or not collected).
- fig6 (Worker creations per million operations): No worker-churn/worker-limits creation-rate data.
- fig7 (Worker lifetime histogram): No procfs worker lifetime samples from churn suites.
- fig9 (Worker-limit effects): No worker-limits suite data.
- fig11 (Representative trace timeline): No correlated trace timeline available (tracing not collected).

## Aggregated measurements by suite

### Suite: contention

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 6.8.0-163-generic | A | 5 | 314562.0 (309681.8–318313.3) | 3.46 | 99.6 | n/a | 10.44 | untraced |
| 6.8.0-163-generic | B | 5 | 314536.5 (308423.7–317679.0) | 3.58 | 100.0 | 4755190 | 0.74 | untraced |
| 6.8.0-163-generic | C | 5 | 170473.7 (169328.4–174376.6) | 5.12 | 54.1 | 2940465 | 28.55 | untraced |
| 6.8.0-163-generic | D | 5 | 170162.5 (168887.9–173321.3) | 5.38 | 54.0 | 0 | 30.02 | untraced |
| 6.8.0-163-generic | E | 5 | 166580.6 (114301.4–170231.7) | 5.63 | 53.6 | 0 | 11.96 | untraced |
| 6.8.0-163-generic | F | 5 | 268493.3 (263940.8–273001.8) | 4.09 | 85.2 | 0 | 1.34 | untraced |
| 6.8.0-163-generic | G | 5 | 313870.3 (310997.2–319427.4) | 3.58 | 100.1 | 0 | 11.68 | untraced |
| 6.8.0-163-generic | H | 5 | 234002.1 (228682.0–235668.0) | 4.35 | 74.1 | 2295121 | 18.09 | untraced |
| 6.8.0-163-generic | I | 5 | 263972.5 (259970.2–266934.4) | 3.84 | 84.0 | 1952380 | 6.49 | untraced |
| 6.8.0-163-generic | J | 5 | 279330.5 (270458.4–280413.1) | 3.84 | 88.6 | 1821774 | 3.47 | untraced |
| 6.8.0-163-generic | K | 5 | 282240.3 (274713.9–283394.4) | 3.71 | 89.5 | 1800170 | 2.01 | untraced |
| 6.8.0-163-generic | L | 5 | 171161.1 (166758.4–171873.2) | 5.38 | 54.1 | 2940319 | 28.96 | untraced |
| 6.8.0-163-generic | M | 5 | 284100.5 (278347.8–286089.2) | 3.84 | 89.4 | 1736399 | 1.88 | untraced |
| 6.8.0-163-generic | N | 5 | 9744.0 (9693.2–9807.9) | 106.50 | 3.1 | 3033076 | 10.26 | untraced |
| 7.0.0-56-generic | A | 5 | 333936.6 (319162.9–336722.0) | 3.33 | 99.9 | n/a | 0.00 | untraced |
| 7.0.0-56-generic | B | 5 | 330803.6 (319882.2–334259.8) | 3.20 | 100.0 | 4755992 | 0.20 | untraced |
| 7.0.0-56-generic | C | 5 | 1002.8 (1000.6–1003.2) | 1015.81 | 0.3 | 4741374 | 0.00 | untraced |
| 7.0.0-56-generic | D | 5 | 1002.9 (995.9–1003.7) | 1015.81 | 0.3 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | E | 5 | 1002.6 (999.0–1005.1) | 1015.81 | 0.3 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | F | 5 | 292310.6 (260267.2–294316.7) | 3.71 | 88.0 | 0 | 0.12 | untraced |
| 7.0.0-56-generic | G | 5 | 331850.4 (319237.3–334193.5) | 3.33 | 100.3 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | H | 5 | 1002.7 (1000.4–1003.0) | 1015.81 | 0.3 | 4740370 | 0.00 | untraced |
| 7.0.0-56-generic | I | 5 | 1002.5 (997.7–1003.3) | 1015.81 | 0.3 | 4741325 | 0.00 | untraced |
| 7.0.0-56-generic | J | 5 | 1003.4 (1000.8–1003.5) | 1015.81 | 0.3 | 4740887 | 0.00 | untraced |
| 7.0.0-56-generic | K | 5 | 1002.4 (999.0–1004.1) | 1015.81 | 0.3 | 4740929 | 0.00 | untraced |
| 7.0.0-56-generic | L | 5 | 1002.9 (1000.5–1003.5) | 1015.81 | 0.3 | 4741243 | 0.00 | untraced |
| 7.0.0-56-generic | M | 5 | 1001.1 (1000.6–1001.5) | 1015.81 | 0.3 | 4740651 | 0.00 | untraced |
| 7.0.0-56-generic | N | 5 | 236524.3 (234162.0–241046.6) | 6.40 | 71.9 | 1292260 | 0.14 | untraced |

### Suite: cpu-pressure

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 7.0.0-56-generic | dedicated-cy-b100-d100 | 5 | 321912.8 (311232.9–327382.3) | 3.58 | 100.0 | 4197611 | 0.20 | untraced |
| 7.0.0-56-generic | shared-cy-b100-d0 | 5 | 325309.4 (315724.8–333016.0) | 3.58 | 101.4 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-cy-b100-d10 | 5 | 295688.4 (287516.8–306388.2) | 3.97 | 92.4 | 401964 | 0.00 | untraced |
| 7.0.0-56-generic | shared-cy-b100-d100 | 5 | 240649.7 (235299.5–249159.1) | 25.60 | 75.9 | 1658702 | 0.14 | untraced |
| 7.0.0-56-generic | shared-cy-b100-d25 | 5 | 254624.9 (249001.7–262829.1) | 14.85 | 79.3 | 938893 | 0.00 | untraced |
| 7.0.0-56-generic | shared-cy-b100-d50 | 5 | 197399.8 (193206.2–201832.3) | 106.50 | 62.1 | 1690856 | 0.00 | untraced |
| 7.0.0-56-generic | shared-cy-b100-d75 | 5 | 147817.8 (145987.6–149273.7) | 106.50 | 45.7 | 2320981 | 0.00 | untraced |
| 7.0.0-56-generic | shared-cy-b100-d90 | 5 | 134938.5 (129190.1–136004.1) | 106.50 | 41.6 | 2536537 | 0.00 | untraced |

### Suite: multi-ring

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 7.0.0-56-generic | mr-dedicated-n3 | 3 | 319738.8 (317890.2–320028.6) | 15.87 | 100.0 | 7997212 | 0.21 | untraced |
| 7.0.0-56-generic | mr-dedicated-n4 | 3 | 480264.2 (480027.8–481382.6) | 14.85 | 100.0 | 12006445 | 0.14 | untraced |
| 7.0.0-56-generic | mr-dedicated-n6 | 3 | 762016.6 (761660.7–762087.3) | 16.38 | 100.0 | 19049730 | 0.00 | untraced |
| 7.0.0-56-generic | mr-dedicated-n8 | 3 | 1051968.0 (1050420.9–1052325.9) | 34.81 | 100.0 | 26387592 | 0.10 | untraced |
| 7.0.0-56-generic | mr-opportunistic-n3 | 3 | 490611.7 (488642.1–491887.1) | 30.72 | 153.7 | 10020438 | 0.20 | untraced |
| 7.0.0-56-generic | mr-opportunistic-n4 | 3 | 601536.9 (600882.5–602321.0) | 32.77 | 125.2 | 13190142 | 0.28 | untraced |
| 7.0.0-56-generic | mr-opportunistic-n6 | 3 | 794000.0 (791296.5–794256.5) | 36.86 | 104.2 | 18626419 | 0.00 | untraced |
| 7.0.0-56-generic | mr-opportunistic-n8 | 3 | 1011594.1 (1010975.9–1012355.1) | 36.86 | 96.1 | 25323239 | 0.07 | untraced |
| 7.0.0-56-generic | mr-shared-n3 | 3 | 775825.1 (770949.5–777051.5) | 17.41 | n/a | 10465029 | 0.17 | untraced |
| 7.0.0-56-generic | mr-shared-n4 | 3 | 1049347.9 (1042115.0–1051149.7) | 17.41 | n/a | 14061341 | 0.00 | untraced |
| 7.0.0-56-generic | mr-shared-n6 | 3 | 1580355.4 (1579105.4–1582674.1) | 17.41 | n/a | 21058474 | 0.02 | untraced |
| 7.0.0-56-generic | mr-shared-n8 | 3 | 2108205.7 (2102286.0–2109477.8) | 17.41 | n/a | 28059487 | 0.00 | untraced |

### Suite: queue-depth

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 6.8.0-163-generic | dedicated-compute-d1 | 3 | 310507.5 (309557.1–317437.3) | 3.71 | 100.0 | 4754218 | 0.64 | untraced |
| 6.8.0-163-generic | dedicated-compute-d16 | 3 | 1147741.4 (1088441.8–1179564.4) | 14.85 | 100.0 | 4755664 | 10.46 | untraced |
| 6.8.0-163-generic | dedicated-compute-d2 | 3 | 583105.5 (579330.6–602552.8) | 3.84 | 100.0 | 4754917 | 0.55 | untraced |
| 6.8.0-163-generic | dedicated-compute-d32 | 3 | 1124786.8 (1102581.8–1253912.9) | 30.72 | 100.0 | 4755527 | 1.66 | untraced |
| 6.8.0-163-generic | dedicated-compute-d4 | 3 | 920843.9 (915262.6–940236.4) | 4.86 | 100.0 | 4753860 | 1.57 | untraced |
| 6.8.0-163-generic | dedicated-compute-d64 | 3 | 1338123.8 (1243231.3–1398517.2) | 51.20 | 100.0 | 4755657 | 0.10 | untraced |
| 6.8.0-163-generic | dedicated-compute-d8 | 3 | 1136152.3 (1077036.5–1190658.1) | 7.93 | 100.0 | 4754762 | 0.23 | untraced |
| 6.8.0-163-generic | shared-compute-d1 | 3 | 171071.0 (167691.9–173248.2) | 5.89 | 54.6 | 2940829 | 27.67 | untraced |
| 6.8.0-163-generic | shared-compute-d16 | 3 | 419610.5 (403443.4–455969.0) | 23.55 | 38.6 | 2910610 | 28.91 | untraced |
| 6.8.0-163-generic | shared-compute-d2 | 3 | 299700.0 (294614.9–311401.1) | 6.91 | 51.7 | 2764404 | 11.56 | untraced |
| 6.8.0-163-generic | shared-compute-d32 | 3 | 243889.4 (242030.9–244766.7) | 3276.80 | 21.8 | 3696306 | 5.74 | untraced |
| 6.8.0-163-generic | shared-compute-d4 | 4 | 449709.4 (424209.6–468675.0) | 8.19 | 48.3 | 2581218 | 6.22 | untraced |
| 6.8.0-163-generic | shared-compute-d64 | 4 | 327153.3 (320761.0–338153.6) | 3145.73 | 24.9 | 3572645 | 2.14 | untraced |
| 6.8.0-163-generic | shared-compute-d8 | 3 | 394625.5 (346974.3–413937.4) | 15.87 | 34.7 | 3171182 | 13.01 | untraced |
| 6.8.0-163-generic | shared-compute-nice19-d1 | 3 | 272226.3 (264432.1–282533.6) | 3.97 | 85.8 | 1780363 | 2.82 | untraced |
| 6.8.0-163-generic | shared-compute-nice19-d16 | 3 | 862608.6 (844225.0–912337.6) | 17.41 | 77.3 | 1032691 | 13.87 | untraced |
| 6.8.0-163-generic | shared-compute-nice19-d2 | 3 | 529536.9 (511849.7–534041.5) | 4.09 | 88.6 | 1362186 | 0.88 | untraced |
| 6.8.0-163-generic | shared-compute-nice19-d32 | 3 | 978448.6 (916904.5–1026308.9) | 31.74 | 83.2 | 1121605 | 4.94 | untraced |
| 6.8.0-163-generic | shared-compute-nice19-d4 | 3 | 839494.1 (790723.8–872202.2) | 5.12 | 91.2 | 740799 | 1.94 | untraced |
| 6.8.0-163-generic | shared-compute-nice19-d64 | 3 | 931163.4 (880910.2–932840.1) | 61.44 | 69.6 | 1507003 | 0.42 | untraced |
| 6.8.0-163-generic | shared-compute-nice19-d8 | 3 | 1056476.4 (1044833.8–1138266.4) | 8.70 | 95.6 | 613754 | 1.60 | untraced |
| 6.8.0-163-generic | shared-park-d1 | 3 | 308948.0 (308266.0–317118.1) | 3.84 | 99.3 | 0 | 6.69 | untraced |
| 6.8.0-163-generic | shared-park-d16 | 3 | 1060204.4 (1042357.7–1204355.4) | 16.38 | 97.4 | 0 | 11.32 | untraced |
| 6.8.0-163-generic | shared-park-d2 | 3 | 576609.5 (574729.8–590802.8) | 4.35 | 98.6 | 0 | 2.15 | untraced |
| 6.8.0-163-generic | shared-park-d32 | 3 | 1263498.2 (1195093.6–1273407.1) | 27.65 | 106.3 | 0 | 1.76 | untraced |
| 6.8.0-163-generic | shared-park-d4 | 3 | 932132.4 (824857.4–982645.3) | 4.86 | 101.2 | 0 | 5.72 | untraced |
| 6.8.0-163-generic | shared-park-d64 | 3 | 1294562.1 (1212664.6–1460290.6) | 53.25 | 97.5 | 0 | 0.08 | untraced |
| 6.8.0-163-generic | shared-park-d8 | 4 | 1068495.4 (971347.1–1176535.0) | 8.45 | 96.6 | 0 | 3.14 | untraced |
| 6.8.0-163-generic | shared-yield-d1 | 3 | 261459.0 (253777.3–267619.6) | 4.35 | 82.4 | 0 | 1.12 | untraced |
| 6.8.0-163-generic | shared-yield-d16 | 3 | 1007037.0 (957517.9–1076077.4) | 17.41 | 91.2 | 0 | 11.95 | untraced |
| 6.8.0-163-generic | shared-yield-d2 | 3 | 498328.0 (491664.2–512106.6) | 4.35 | 85.0 | 0 | 0.91 | untraced |
| 6.8.0-163-generic | shared-yield-d32 | 3 | 1105048.7 (1042279.2–1201444.1) | 30.72 | 95.8 | 0 | 18.97 | untraced |
| 6.8.0-163-generic | shared-yield-d4 | 3 | 845780.6 (773332.0–875735.9) | 5.12 | 91.8 | 0 | 7.05 | untraced |
| 6.8.0-163-generic | shared-yield-d64 | 3 | 1375728.7 (1321684.2–1397216.4) | 47.10 | 104.4 | 0 | 0.05 | untraced |
| 6.8.0-163-generic | shared-yield-d8 | 3 | 1013309.9 (972323.6–1138332.4) | 9.21 | 90.3 | 0 | 5.92 | untraced |
| 7.0.0-56-generic | dedicated-compute-d1 | 5 | 325787.4 (296204.8–330632.2) | 3.58 | 100.0 | 4755151 | 0.10 | untraced |
| 7.0.0-56-generic | dedicated-compute-d16 | 5 | 1425192.5 (1390555.6–1484817.4) | 11.78 | 100.0 | 4733411 | 0.00 | untraced |
| 7.0.0-56-generic | dedicated-compute-d2 | 5 | 615323.7 (545852.3–633510.0) | 3.71 | 100.0 | 4753440 | 0.00 | untraced |
| 7.0.0-56-generic | dedicated-compute-d32 | 5 | 1603405.3 (1552433.0–1707190.0) | 20.48 | 100.0 | 4755116 | 0.00 | untraced |
| 7.0.0-56-generic | dedicated-compute-d4 | 5 | 982540.5 (948072.7–1001515.7) | 4.61 | 100.0 | 4755061 | 0.00 | untraced |
| 7.0.0-56-generic | dedicated-compute-d64 | 5 | 1766902.7 (1608624.7–1829417.3) | 36.86 | 100.0 | 4752799 | 0.00 | untraced |
| 7.0.0-56-generic | dedicated-compute-d8 | 5 | 1298307.1 (1255843.0–1347589.2) | 6.91 | 100.0 | 4755037 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-d1 | 5 | 1002.0 (1001.2–1002.4) | 1015.81 | 0.3 | 4738354 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-d16 | 5 | 16035.3 (16001.1–16053.4) | 1015.81 | 1.1 | 4698046 | 4.15 | untraced |
| 7.0.0-56-generic | shared-compute-d2 | 4 | 2003.3 (2000.1–2005.3) | 1015.81 | 0.3 | 4737867 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-d32 | 5 | 32059.8 (32041.7–32069.4) | 1015.81 | 2.0 | 4638252 | 1.04 | untraced |
| 7.0.0-56-generic | shared-compute-d4 | 5 | 4014.0 (3994.1–4028.4) | 1015.81 | 0.4 | 4730553 | 16.61 | untraced |
| 7.0.0-56-generic | shared-compute-d64 | 5 | 64025.7 (62865.2–64108.9) | 1015.81 | 3.6 | 4510892 | 1.04 | untraced |
| 7.0.0-56-generic | shared-compute-d8 | 5 | 8008.8 (8005.9–8019.5) | 1015.81 | 0.6 | 4724044 | 8.33 | untraced |
| 7.0.0-56-generic | shared-compute-nice19-d1 | 5 | 1002.8 (1000.8–1003.5) | 1015.81 | 0.3 | 4740786 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-nice19-d16 | 5 | 16012.9 (15984.1–16049.1) | 1015.81 | 1.1 | 4701408 | 2.08 | untraced |
| 7.0.0-56-generic | shared-compute-nice19-d2 | 5 | 2002.8 (2001.9–2006.3) | 1015.81 | 0.3 | 4733554 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-nice19-d32 | 5 | 32037.4 (32018.2–32081.1) | 1015.81 | 2.0 | 4638467 | 0.00 | untraced |
| 7.0.0-56-generic | shared-compute-nice19-d4 | 5 | 4006.3 (4002.8–4010.5) | 1015.81 | 0.4 | 4732531 | 8.32 | untraced |
| 7.0.0-56-generic | shared-compute-nice19-d64 | 5 | 64074.8 (63904.1–64177.2) | 1015.81 | 3.6 | 4517652 | 1.04 | untraced |
| 7.0.0-56-generic | shared-compute-nice19-d8 | 5 | 8017.6 (8004.8–8030.2) | 1015.81 | 0.6 | 4721523 | 4.16 | untraced |
| 7.0.0-56-generic | shared-park-d1 | 5 | 330760.4 (320500.1–336065.8) | 3.33 | 101.0 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-park-d16 | 5 | 1471434.9 (1388239.3–1486916.0) | 11.78 | 101.3 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-park-d2 | 5 | 608429.8 (597856.6–621962.7) | 3.71 | 98.9 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-park-d32 | 5 | 1566841.8 (1435557.9–1665714.9) | 21.50 | 97.6 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-park-d4 | 5 | 976143.5 (949792.0–1017780.3) | 4.61 | 100.4 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-park-d64 | 5 | 1805087.2 (1710922.2–1916300.2) | 34.81 | 106.2 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-park-d8 | 5 | 1303956.6 (1207504.3–1318368.2) | 6.91 | 100.4 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-yield-d1 | 5 | 282123.9 (269984.5–294138.2) | 4.09 | 87.8 | 0 | 0.23 | untraced |
| 7.0.0-56-generic | shared-yield-d16 | 5 | 1426750.4 (1361903.0–1497667.8) | 11.78 | 100.3 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-yield-d2 | 5 | 555121.0 (529635.4–567641.9) | 3.84 | 89.6 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-yield-d32 | 5 | 1555159.8 (1545300.0–1688201.0) | 20.48 | 98.9 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-yield-d4 | 5 | 933048.9 (889445.0–947259.6) | 4.61 | 94.1 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-yield-d64 | 5 | 1726204.1 (1688460.7–1816081.0) | 38.91 | 100.3 | 0 | 0.00 | untraced |
| 7.0.0-56-generic | shared-yield-d8 | 5 | 1392979.4 (1352666.7–1413094.6) | 6.91 | 106.0 | 0 | 0.00 | untraced |

### Suite: smoke

| Kernel | Config | n | IOPS median (min–max) | P99 µs median | Retention % | Compute/s median | Creates/1M ops | Prov. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 6.8.0-163-generic | forced-async-dedicated | 1 | 316807.4 (316807.4–316807.4) | 3.46 | n/a | 4754647 | 0.00 | untraced |
| 6.8.0-163-generic | forced-async-shared | 1 | 174692.9 (174692.9–174692.9) | 4.35 | n/a | 2940479 | 14.31 | untraced |
| 6.8.0-163-generic | forced-async-shared-park | 1 | 319123.3 (319123.3–319123.3) | 3.46 | n/a | 0 | 10.97 | untraced |
| 6.8.0-163-generic | forced-async-shared-yield | 1 | 271616.6 (271616.6–271616.6) | 3.97 | n/a | 0 | 1.84 | untraced |
| 6.8.0-163-generic | multiring-dedicated-n3 | 1 | 165354.3 (165354.3–165354.3) | 14.85 | n/a | 8273940 | 0.00 | untraced |
| 6.8.0-163-generic | sync-pread | 1 | 2684603.9 (2684603.9–2684603.9) | 0.46 | n/a | n/a | 0.00 | untraced |
| 6.8.0-163-generic | uring-ordinary | 1 | 1815172.6 (1815172.6–1815172.6) | 0.61 | n/a | n/a | 0.00 | untraced |
| 7.0.0-56-generic | forced-async-dedicated | 1 | 324997.4 (324997.4–324997.4) | 3.46 | n/a | 4629358 | 1.54 | untraced |
| 7.0.0-56-generic | forced-async-shared | 1 | 1000.1 (1000.1–1000.1) | 1015.81 | n/a | 4737315 | 0.00 | untraced |
| 7.0.0-56-generic | forced-async-shared-park | 1 | 324508.0 (324508.0–324508.0) | 3.33 | n/a | 0 | 0.00 | untraced |
| 7.0.0-56-generic | forced-async-shared-yield | 1 | 288207.8 (288207.8–288207.8) | 3.71 | n/a | 0 | 0.00 | untraced |
| 7.0.0-56-generic | multiring-dedicated-n3 | 1 | 164654.9 (164654.9–164654.9) | 14.85 | n/a | 8243186 | 0.00 | untraced |
| 7.0.0-56-generic | sync-pread | 1 | 2878156.5 (2878156.5–2878156.5) | 0.45 | n/a | n/a | 0.00 | untraced |
| 7.0.0-56-generic | uring-ordinary | 1 | 1832673.3 (1832673.3–1832673.3) | 0.61 | n/a | n/a | 0.00 | untraced |

## Invalid trials

| Kernel | Suite | Config | Reason |
| --- | --- | --- | --- |
| 7.0.0-56-generic | queue-depth | shared-compute-d2 | unexpected_storage_reads |

## Method, metrics and limitations

- **Metrics.** Throughput retention is shared IOPS divided by the matched dedicated baseline (configuration B in the contention matrix, or the suite's declared baseline). Throughput loss = 100 × (1 − retention). P99 amplification = shared P99 / baseline P99. Useful computation retention = shared useful work units/s / independent baseline. Worker creations/exits per million operations use measured completed operations. CPU efficiency = completed operations / process-wide measured CPU seconds. Percentiles are not summed across threads; multi-ring latency histograms are merged.
- **Statistics.** Tables show medians and min–max across independent process-per-trial repetitions. The CSV adds coefficient of variation and a 95% confidence interval for the mean when at least two independent repetitions exist. Paired differences use the matching baseline repetition where present. Correlated operations inside one trial are not treated as independent repetitions.
- **Worker lifecycle.** Counts and lifetimes come from `/proc/self/task` snapshots (`workers.csv`) and may miss workers shorter than the poll interval; they are labelled estimates. Kernel tracing is required for exact counts and scheduling-delay distributions.
- **Workload.** The cached-read workload is closed-loop and excludes warm-up. At depth 1 it has no request queueing beyond the measured operation, so coordinated omission is bounded by producer-side delay; higher depths introduce queueing that belongs in the reported latency. Write/fsync cases distinguish durable batch ordering, linked write+fsync pairs and intentionally unordered pool stress.
- **Scope.** These results do not isolate the CFS→EEVDF transition (no pre-EEVDF baseline kernel is included). Only the listed kernel(s), host, filesystem and storage were measured.

## Provenance

- Benchmark git commit(s): a3c9e5e1c347, d6740221edec, d6740221edec-dirty, f83e8547ca60
- Benchmark binary SHA-256: 38e96e26ed31e158…, 8e213b489124c970…
- Compiler: g++ 13.3.0
- liburing: 2.5
- Raw trial records: `results`; aggregate CSV: `aggregated.csv`; per-trial CSV: `trials.csv`.

