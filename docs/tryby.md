# Pompa i zawór — diagramy przejść

Przycisk **B** przełącza zawór. Przez BLE polecenie `Valve:1;` zamyka go, a `Valve:0;` otwiera. **A** zależy od trybu. Przez BLE można jawnie wybrać włączenie (`Pump:1;`) lub wyłączenie (`Pump:0;`).

Wybór trybu przez BLE zatrzymuje silnik i zachowuje położenie zaworu. W każdym trybie automatycznym otwarty zawór blokuje pracę silnika. Przed uruchomieniem pompy trzeba go zamknąć.

## 1. Sterowanie ręczne

![Cztery kombinacje stanu pompy i zaworu oraz osiem przejść](manual.svg)

**A** przełącza silnik. Włączenie zamyka zawór, wyłączenie zachowuje jego położenie. **B** pozwala otworzyć zawór podczas pompowania. Ponowne polecenie BLE `Pump:1;` zamknie wtedy zawór, a naciśnięcie A zatrzyma pompę.

## 2. Jednorazowe osiągnięcie celu

![Pompowanie do osiągnięcia zadanego ciśnienia](oneshot.svg)

**A** przełącza silnik. Pompa zatrzymuje się, gdy zmierzone ciśnienie **p** osiągnie wartość zadaną **T** (`TargetPressure`) lub spadnie poniżej niej. Późniejszy wzrost ciśnienia ani ponowne zamknięcie zaworu nie uruchamiają pompy. Potrzebne jest A lub `Pump:1;`.

## 3. Utrzymywanie wartości zadanej

![Sterowanie regulacją z celem ustawionym przez BLE](target.svg)

`automatic` jest aliasem `target_hysteresis`. Po wyborze trybu regulacja jest wyłączona. **A przełącza regulator**, nawet gdy silnik chwilowo stoi. Przy zamkniętym zaworze włączenie uruchamia pompę, a od kolejnego cyklu jej pracą steruje [regulator](#5-praca-silnika).

Otwarcie zaworu zatrzymuje silnik i zachowuje stan regulatora. Po zamknięciu aktywny regulator znów ocenia ciśnienie. Aby wyłączyć go podczas postoju, użyj A lub `Pump:0;`.

## 4. Utrzymywanie zapamiętanego ciśnienia

![Pompowanie wstępne, zapamiętanie celu i utrzymywanie ciśnienia](current.svg)

Wybór trybu od razu zapisuje bieżący pomiar jako cel **T**, również przy otwartym zaworze. Wejście do diagramu następuje po prawej stronie, zależnie od położenia zaworu. Polecenie otwarcia zaworu kasuje cel.

- **Silnik stoi** — A lub `Pump:1;` przy zamkniętym zaworze rozpoczyna pompowanie wstępne z pełną mocą.
- **Silnik pracuje** — A zatrzymuje go i zapisuje bieżące ciśnienie. Dotyczy to również automatycznego dopompowywania.
- **Zapisz p jako cel** — `Pump:0;` zapisuje pomiar także podczas postoju. Przy zamkniętym zaworze [regulator](#5-praca-silnika) utrzymuje nowy cel. Samoczynne zatrzymanie silnika nie zmienia celu.

## 5. Praca silnika

Ten diagram uzupełnia grupy 3 i 4. Obowiązuje przy aktywnej regulacji, zamkniętym zaworze i znanym celu, poza pompowaniem wstępnym. Czytaj tylko warunek odpowiadający wybranemu algorytmowi.

![Warunki załączenia i zatrzymania silnika dla histerezy i PID](motor.svg)

| Algorytm | Kiedy silnik rusza | Kiedy się zatrzymuje |
|---|---|---|
| H — oba tryby z histerezą | Ciśnienie przekracza cel powiększony o **D** (`PressureDeadzone`). | Ciśnienie osiąga cel lub spada poniżej niego. |
| PID — oba tryby adaptacyjne | Regulator wylicza dodatnie wypełnienie PWM. | Wypełnienie spada do zera. Przy **p ≤ T** regulator zawsze zwraca zero. |

Przykład dla histerezy przy **T = −500 hPa** i **D = 50 hPa**. Pompa zatrzyma się przy −500 hPa. Przy −450 hPa nadal stoi, a przy −449 hPa ruszy.

## Przejścia wspólne i ograniczenia

Diagramy zakładają sprawny czujnik, odblokowane przyciski i dostępny czas pracy. Pomijają powtórzenia poleceń bez zmiany stanu.

- `MaxPumping` zatrzymuje silnik i pozostawia zawór w dotychczasowym położeniu. Przy domyślnej blokadzie ponowny start wymaga zakończenia sesji, czyli zatrzymanej pompy i otwartego zaworu. Przy `PumpTimeoutLatch:0;` zatrzymanie zeruje licznik pompowania.
- `MaxSession`, kalibracja i awaria czujnika zatrzymują silnik i otwierają zawór. Po zatrzaśnięciu błędu sterownik blokuje uruchomienie.

[Powrót do README](../README.MD)
