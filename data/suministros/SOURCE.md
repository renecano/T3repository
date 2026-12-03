# SOURCE — `suministros.csv` (catálogo IFRC/ICRC)

Generado por `scripts/data/suministros.py` desde `scripts/data/suministros.json`; no se edita a mano.

## Fuente y licencia

- **Fuente: IFRC/ICRC Emergency Items Catalogue (Standard Products Catalogue)**, <https://itemscatalogue.redcross.int/>. Una ficha por artículo (URL en la tabla).
- Fecha de consulta: **2026-12-03**. El sitio dice "NO LONGER UPDATED / New edition in
  preparation": cada ficha trae su propia fecha de actualización.
- Licencia (<https://itemscatalogue.redcross.int/legal.aspx>): "all Standard Products Catalogue content (including item specifications and item codes) may be copied and distributed freely. However, in case of any modification to the Standard Products Catalogue content, such replication and attribution to the Red Cross and Red Crescent is prohibited."
- `ID` (código) y `Nombre` (descripción) se copian sin cambios.
- **`Peso_Kg` es una columna derivada** (redondeo hacia arriba, regla 2). El peso de envío de la ficha se
  conserva **sin modificar** en la columna `Peso_Envio_Kg_Ficha` de `suministros_fuente.csv` y en la tabla
  de artículos. Selección y redondeo son del equipo T3, no de la Cruz Roja.

## Reglas

1. **`Valor` = personas que cubre una unidad**, solo si la ficha lo dice explícitamente (cita literal abajo).
   "Familia" se convierte en personas solo si la ficha da el tamaño.
2. **`Peso_Kg` = peso de envío de la ficha ("Ship. weight") redondeado hacia arriba** al kg siguiente: el
   contrato pide enteros y así la carga elegida nunca rebasa la capacidad real del vehículo.
3. Solo artículos que se entregan a personas, familias o a quien las atiende (clínicas, puntos de agua). Se
   excluyen los kits de registro y distribución y el equipo administrativo del personal.
4. Solo artículos de **1000 kg o menos**: la carga de la pick-up de la demo; lo más
   pesado no cabe en ella.
5. Se excluyen las fichas con dos cifras o un rango, las que cuentan otra cosa (tratamientos, cuerpos), las
   que dicen "familia" sin tamaño y las que dan 0 kg.

Cada excluido aparece abajo con su motivo.

## Límites

- Las personas cubiertas no tienen la misma duración: un kit puede ser por 3 días, 1 mes o 3 meses, y
  varias cifras son máximos ("up to"). `Valor` suma personas, no personas-día.
- Mezcla artículos para familias (5 personas) con juegos médicos y grifos colectivos (50 a 10 000 personas):
  la mochila prefiere los segundos porque cubren más personas por kg.
- Con los camiones de 8 y 16 t caben los 15 artículos; esas capacidades solo sirven para medir tiempos.
- Pesos y cifras de un catálogo internacional, no de inventarios de Toluca o Metepec.

## Capacidades de vehículo (parámetro `capacity`, del mismo catálogo)

| Código | Vehículo | `capacity` (kg) | Cita | Ficha actualizada | URL |
|---|---|---:|---|---|---|
| `TTOY079H01` | Toyota Land Cruiser HZJ79 pick-up | 1000 | "Payload: recommended max. 1000kg" | 2021-03-17 | <https://itemscatalogue.redcross.int/support--5/vehicles-and-consumables--28/cars--16/toyota-land-cruiser-hzj79-pick-up--TTOY079H01.aspx> |
| `TMISTRUC01` | TRUCK, 4X4 heavy duty, diesel, max.payload 8tons | 8000 | "TRUCK, 4X4 heavy duty, diesel, max.payload 8tons" | 2021-03-17 | <https://itemscatalogue.redcross.int/support--5/vehicles-and-consumables--28/trucks--116/truck-4x4-up-to-8-tons-load--TMISTRUC01.aspx> |
| `TMISTRUC02` | TRUCK, 6X4 heavy duty, diesel, max.payload 16tons | 16000 | "TRUCK, 6X4 heavy duty, diesel, max.payload 16tons" | 2018-12-31 | <https://itemscatalogue.redcross.int/support--5/vehicles-and-consumables--28/trucks--116/truck-6x4-up-to-16-tons-load--TMISTRUC02.aspx> |

## Artículos (15)

| `ID` | `Nombre` | Peso ficha (kg) | `Peso_Kg` | `Valor` (personas) | Cita | Ficha actualizada | URL |
|---|---|---:|---:|---:|---|---|---|
| `KRELCOOSETA` | KITCHEN SET familly of 5 persons, type "A" | 5 | 5 | 5 | "Cooking and serving utensils for 5 people" | 2022-02-28 | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KRELCOOSETA> |
| `KRELCOOSETB` | KITCHEN SET familly of 5 persons, type "B" | 5 | 5 | 5 | "Cooking and serving utensils for 5 people" | 2022-02-28 | <https://itemscatalogue.redcross.int/relief--4/household--8/household-equipment-kits-and-sets--53/kitchen-set-type-b--KRELCOOSETB.aspx> |
| `KRELHYPA05P` | HYGIENIC PARCEL for 5 persons/1 month | 8.1 | 9 | 5 | "HYGIENIC PARCEL for 5 persons/1 month" | 2022-06-01 | <https://itemscatalogue.redcross.int/wash--6/hygiene--9/hygiene-products--54/hygiene-parcel--HHYGPERS10.aspx> |
| `HSHETENTF18` | TENT, FAMILY, geodesic 18m2, double fly | 48 | 48 | 5 | "for a family of five persons" | 2025-03-12 | <https://itemscatalogue.redcross.int/relief--4/shelter-and-construction-materials--23/family-tents-tarpaulins-accessories--38/family-tent-geodesic--HSHETENT11.aspx> |
| `HSHETENTF19F` | TENT, FRAMED, FAMILY, 19m², double fold, connectable by two | 78 | 78 | 5 | "Frame tent for a family of 5 persons" | 2019-03-18 | <https://itemscatalogue.redcross.int/relief--4/shelter-and-construction-materials--23/family-tents-tarpaulins-accessories--38/family-tent-ridge-framed-connectable--HSHETENT07.aspx> |
| `HHEASTOHWHC2` | STOVE/HEATER, wood/coal burner, 'REDI CAL C2', + cook.pot | 35 | 35 | 20 | "cook for up to 20 persons at the same time" | 2019-03-18 | <https://itemscatalogue.redcross.int/relief--4/household--8/stoves-and-heaters--108/stove-firewood-heating-and-cooking--HHEASTOH01.aspx> |
| `KRELCOOSKITF` | KIT, KITCHEN, feeding center, 500 children | 610 | 610 | 500 | "feeding center, 500 children" | 2019-03-18 | <https://itemscatalogue.redcross.int/emergency-preparedness--3/health-kits-and-sets--7/kitchen-and-feeding-center-kits--64/kitchen-and-feeding-center-kits--KRELCOOSKITC.aspx> |
| `KMEDKIAE01B` | IEHK, BASIC UNIT, 1.000 persons/3month, without malaria | 45 | 45 | 1000 | "IEHK, BASIC UNIT, 1.000 persons/3month" | 2019-03-20 | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDKIAE01B> |
| `KMEDKIAE01BM` | IEHK, MALARIA MODULE for 1 BASIC UNIT, 1.000 persons/3month | 24 | 24 | 1000 | "IEHK, MALARIA MODULE for 1 BASIC UNIT, 1.000 persons/3month" | 2019-03-20 | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDKIAE01BM> |
| `KMEDKIAE01SM` | IEHK, MALARIA MODULE for 1 SUPPLEM.UNIT 10.000 person/3month | 1.58 | 2 | 10000 | "IEHK, MALARIA MODULE for 1 SUPPLEM.UNIT 10.000 person/3month" | 2019-03-20 | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDKIAE01SM> |
| `KMEDSDIS05` | SET, DISINFECTANTS, for 50 patients, hospitalized | 63 | 63 | 50 | "SET, DISINFECTANTS, for 50 patients, hospitalized" | 2019-03-20 | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDSDIS05> |
| `KMEDSANE05B` | SET, ANAESTHESIA, BASIC MATERIAL, for 50 hosp. single use | 3.5 | 4 | 50 | "For 50 war-wounded patients" | 2019-03-20 | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDSANE05B> |
| `KMEDSEXC01` | SET, EXTRICATION COLLARS, 6 sizes, with tracheal openenin | 2.6 | 3 | 50 | "For 50 war-wounded patients" | 2019-03-20 | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDSEXC01> |
| `KWATRAMP06S` | KIT, WATER TAP STAND, 6 self-closing taps | 40 | 40 | 1000 | "One stand can serve 1000 people" | 2018-12-31 | <https://itemscatalogue.redcross.int/wash--6/water--30/valves-and-taps-tap-stands--118/tap-stand--KWATRAMP06.aspx> |
| `KWATRAMP06T` | KIT, WATER TAP STAND, 6 taps 1/4 turn | 52 | 52 | 1000 | "One stand can serve 1000 people" | 2018-12-31 | <https://itemscatalogue.redcross.int/wash--6/water--30/valves-and-taps-tap-stands--118/tap-stand--KWATRAMP06.aspx> |

## Excluidos (40)

| Código | Motivo | URL |
|---|---|---|
| `KADMLIFE02` | equipo administrativo para el personal de la Cruz Roja, no se entrega a personas o familias (la ficha dice 2 personas) | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KADMLIFE02> |
| `KADMLIFE08B` | equipo administrativo para el personal de la Cruz Roja, no se entrega a personas o familias (la ficha dice 8 personas) | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KADMLIFE08B> |
| `KADMLIFE08K` | equipo administrativo para el personal de la Cruz Roja, no se entrega a personas o familias (la ficha dice 8 personas) | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KADMLIFE08K> |
| `UADMPFKIAMRC` | equipo administrativo para el personal de la Cruz Roja, no se entrega a personas o familias (la ficha dice 4 personas) | <https://itemscatalogue.redcross.int/emergency-preparedness--5/administration--2/kits-administration-identification--65/eru-delegate-package-for-4-person-team-american-rc--UADMPFKIAMRC.aspx> |
| `KRELCOOSKITC` | pesa 1033 kg: más que la carga de la pick-up de la demo (1 000 kg) (la ficha dice 1000 personas) | <https://itemscatalogue.redcross.int/emergency-preparedness--3/health-kits-and-sets--7/kitchen-and-feeding-center-kits--64/kitchen-and-feeding-center-kits--KRELCOOSKITC.aspx> |
| `KMEDKIAE01` | pesa 1133 kg: más que la carga de la pick-up de la demo (1 000 kg) (la ficha dice 10000 personas) | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDKIAE01> |
| `KWATNEACK02T` | pesa 1420 kg: más que la carga de la pick-up de la demo (1 000 kg) (la ficha dice 2000 personas) | <https://itemscatalogue.redcross.int/emergency-preparedness--6/water-and-sanitation-eru--31/water-and-sanitation-disaster-response--126/kit-2-watsan-disaster-response-tablets-2000-beneficiaries--KWATNEACK02T.aspx> |
| `KWATNEACK05` | pesa 3500 kg: más que la carga de la pick-up de la demo (1 000 kg) (la ficha dice 5000 personas) | <https://itemscatalogue.redcross.int/emergency-preparedness--6/water-and-sanitation-eru--31/water-and-sanitation-disaster-response--126/kit-5-watsan-disaster-response-5000-beneficiaries--KWATNEACK05.aspx> |
| `KWATNEACK10` | pesa 7000 kg: más que la carga de la pick-up de la demo (1 000 kg) (la ficha dice 10000 personas) | <https://itemscatalogue.redcross.int/emergency-preparedness--6/water-and-sanitation-eru--31/water-and-sanitation-disaster-response--126/kit-10-watsan-disaster-response-10000-beneficiaries--KWATNEACK10.aspx> |
| `UWATMM15COMP` | pesa 22000 kg: más que la carga de la pick-up de la demo (1 000 kg) (la ficha dice 15000 personas) | <https://itemscatalogue.redcross.int/emergency-preparedness--6/water-and-sanitation-eru--31/water-and-sanitation-disaster-response--126/eru-water-and-sanitation-module-15-m15--UWATMM15COMP.aspx> |
| `UWATMM40COMP` | pesa 25000 kg: más que la carga de la pick-up de la demo (1 000 kg) (la ficha dice 40000 personas) | <https://itemscatalogue.redcross.int/emergency-preparedness--6/water-and-sanitation-eru--31/water-and-sanitation-disaster-response--126/eru-water-and-sanitation-module-40-m40--UWATMM40COMP.aspx> |
| `UMEDBHCU1` | pesa 9900 kg: más que la carga de la pick-up de la demo (1 000 kg) (la ficha dice 30000 personas) | <https://itemscatalogue.redcross.int/emergency-preparedness--3/health-eru--6/bhc-modules-item-lists--9/eru-basic-health-care-unit-complete--UMEDBHCU1.aspx> |
| `UMEDBHCUSRC` | pesa 9900 kg: más que la carga de la pick-up de la demo (1 000 kg) (la ficha dice 30000 personas) | <https://itemscatalogue.redcross.int/emergency-preparedness--3/health-eru--6/bhc-information-per-ns--8/eru-basic-health-care-unit-complete-spannish-red-cross--UMEDBHCUSRC.aspx> |
| `UMEDHOSP1` | pesa 60000 kg: más que la carga de la pick-up de la demo (1 000 kg) (la ficha dice 250000 personas) | <https://itemscatalogue.redcross.int/emergency-preparedness--3/health-eru--6/eru-referral-hospital-item-lists--34/eru-referral-hospital-complete--UMEDHOSP1.aspx> |
| `KRELDISF50K` | kit de registro o distribución: equipo para organizar el reparto, no se entrega a personas o familias (la ficha dice 50000 personas) | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KRELDISF50K> |
| `KRELDISR50K` | kit de registro o distribución: equipo para organizar el reparto, no se entrega a personas o familias (la ficha dice 50000 personas) | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KRELDISF50K> |
| `KRELREGI50K` | kit de registro o distribución: equipo para organizar el reparto, no se entrega a personas o familias (la ficha dice 50000 personas) | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KRELDISF50K> |
| `KMEDKFAI01B` | da dos cifras: 5 heridos graves o 10 leves | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDKFAI01B> |
| `KMEDSDRE01` | da dos cifras: 10 pacientes graves o 100 a 150 curaciones simples | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDSDRE01> |
| `KMEDSDRE01B` | da dos cifras: 10 pacientes con quemaduras graves o 20 a 30 curaciones | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDSDRE01B> |
| `KMEDSINF02` | da dos cifras: 50 heridos o 17 hospitalizados | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDSINF02> |
| `KMEDSANE05S` | cubre el 25 % de 50 pacientes; no da personas por unidad | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDSANE05S> |
| `UMEDRDEH1NRC` | da un rango (50 a 100 pacientes) por un máximo de 10 días | <https://itemscatalogue.redcross.int/emergency-preparedness--3/health-eru--6/rapid-deployment-emergency-hospital--96/rapid-deployment-emergency-hospital--UMEDRDEH1NRC.aspx> |
| `WSANSQPL001` | da dos cifras: 50 personas al inicio de la emergencia y 20 después | <https://itemscatalogue.redcross.int/wash--6/sanitation--22/excreta-disposal--35/squatting-plate-polypropylene--WSANSQPL01.aspx> |
| `KMEDKCHO01` | cuenta tratamientos (625), no personas | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KMEDKCHO01> |
| `KSANKBOD01` | cuenta cuerpos (100), no personas atendidas | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KSANKBOD01> |
| `KSANKBOD02` | cuenta cuerpos (100), no personas atendidas | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KSANKBOD02> |
| `KSANKBOD03` | cuenta cuerpos (100), no personas atendidas | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KSANKBOD03> |
| `KRELHOUSKA` | solo su componente (juego de cocina) dice 5 personas; el kit no lo dice | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KRELHOUSKA> |
| `KRELHOUSKB` | solo su componente (juego de cocina) dice 5 personas; el kit no lo dice | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KRELHOUSKA> |
| `KRELSHEK01` | dice "one kit per family" sin el tamaño de la familia | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KRELSHEK01> |
| `KRELSHEK02` | dice "one kit per family" sin el tamaño de la familia | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KRELSHEK02> |
| `HCONJCANP20` | dice "family use" sin el tamaño de la familia | <https://itemscatalogue.redcross.int/relief--4/household--8/household-equipment-kits-and-sets--53/jerrycan-plastic-rigid--HCONJCAN01.aspx> |
| `EELELAPOLASO2` | dice "for family usage" sin el tamaño de la familia | <https://itemscatalogue.redcross.int/emergency-preparedness--4/power-supply-and-electrical-equipment--18/lamps--72/solar-lamp-for-distribution--EELELAMP07.aspx> |
| `HHEASTOVKSV1` | dice "small family" / "large family" sin el tamaño | <https://itemscatalogue.redcross.int/relief--4/household--8/stoves-and-heaters--108/stove-liquid-fuel--HHEASTOV02.aspx> |
| `HSHETENTF16C` | no dice personas (remite al modelo HSHETENTF18) | <https://itemscatalogue.redcross.int/relief--4/shelter-and-construction-materials--23/family-tents-tarpaulins-accessories--38/family-tent-ridge--HSHETENT01.aspx> |
| `KADMLIFE08F` | la ficha da 0 kg de peso de envío | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KADMLIFE08F> |
| `KADMLIFE16TC` | la ficha da 0 kg de peso de envío | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KADMLIFE16TC> |
| `KRELFOPA05P` | la ficha da 0 kg de peso de envío | <https://itemscatalogue.redcross.int/detail.aspx?itemcode=KRELFOPA01P> |
| `UMEDBHCUFRC` | su ficha no da la población (solo la de UMEDBHCU1 y UMEDBHCUSRC) | <https://itemscatalogue.redcross.int/emergency-preparedness--3/health-eru--6/bhc-information-per-ns--8/eru-basic-health-care-unit-complete-french-red-cross--UMEDBHCUFRC.aspx> |

## Generación

- Comando: `python -I scripts/data/suministros.py`
- Comprobar que las fichas siguen diciendo lo mismo: `python -I scripts/data/suministros.py --verify-online`
