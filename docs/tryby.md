# Pompa i zawór — diagramy przejść

Przycisk **B** przełącza zawór. Przez BLE polecenie `Valve:1;` zamyka go, a `Valve:0;` otwiera. **A** zależy od trybu. Przez BLE można jawnie wybrać włączenie (`Pump:1;`) lub wyłączenie (`Pump:0;`).

Udany wybór trybu przez BLE zatrzymuje silnik i zachowuje położenie zaworu. W każdym trybie otwarty zawór blokuje pracę silnika. W trybie `manual`, we wszystkich trybach `target_*` oraz w `current_*` bez zapisanego celu sterownik sam zamyka zawór przy starcie. W `current_*` z zapisanym celem trzeba zamknąć zawór przed startem.

## Kiedy pompa ruszy ponownie?

Tabela opisuje pracę przy dostępnych limitach czasu. **A** i **B** oznaczają przyciski pilota. Etykiety `Pump` i `Valve` oznaczają polecenia BLE.

| Tryb lub etap | Co zatrzymuje silnik przy zamkniętym zaworze? | Czy wznowi pracę sam? |
|---|---|---|
| `manual` | A lub `Pump:0;`. Ciśnienie nie wpływa na pracę. | Nie. Start wymaga A lub `Pump:1;`. |
| `target_oneshot` | Osiągnięcie celu albo A lub `Pump:0;`. | Nie. Każdy cykl wymaga nowego polecenia startu. |
| `current_*` podczas pompowania wstępnego | A lub `Pump:0;` zatrzymuje silnik i zapisuje pomiar. | Po zapisie celu rozpoczyna się automatyczna regulacja. |
| Oba tryby z histerezą podczas regulacji | Osiągnięcie lub przekroczenie celu. | Tak, po przekroczeniu progu wznowienia. |
| Oba tryby adaptacyjne podczas regulacji | Regulator ustawia PWM na zero. | Tak, gdy regulator ponownie wyliczy dodatnie PWM. |

Automatyczne wznowienie wymaga aktywnej regulacji, znanego celu i zamkniętego zaworu. [Limity czasu i awarie](#przejścia-wspólne-i-ograniczenia) mogą przerwać pracę w każdym trybie.

## Kierunek regulacji

Podłącz odpowiedni króciec przed uruchomieniem. Sterownik wybiera kierunek według znaku celu **T**. Nie wykrywa połączenia węża ani nie przełącza króćców. **p** oznacza bieżący pomiar, **D** to szerokość histerezy (`PressureDeadzone`).

| Cel T | Króciec | Zatrzymanie | Wznowienie z histerezą | Błąd E |
|---|---|---|---|---|
| T ≤ 0 hPa | ssawny | p ≤ T | p > T + D | p − T |
| T > 0 hPa | tłoczny | p ≥ T | p < T − D | T − p |

Przy celu **0 hPa** pompa może obniżyć dodatnie ciśnienie do zera. Przy ujemnym pomiarze pozostanie wyłączona. Przejście pomiaru przez zero nie zmienia kierunku regulacji.

## 1. Sterowanie ręczne

![Trzy stany pompy i zaworu oraz sześć przejść](manual.svg)

**A** przełącza silnik. Włączenie zamyka zawór, wyłączenie zachowuje jego położenie. **B** lub `Valve:0;` podczas pompowania najpierw zatrzymuje silnik, a następnie otwiera zawór i kończy sesję. Samo zamknięcie zaworu nie uruchamia pompy. Do ponownego startu służy A lub `Pump:1;`.

## 2. Jednorazowe osiągnięcie celu

Na diagramie **E** oznacza błąd z tabeli kierunku regulacji. Dodatnia wartość oznacza, że do celu trzeba jeszcze pompować.

![Pompowanie do osiągnięcia zadanego ciśnienia](oneshot.svg)

**A** lub `Pump:1;` przy wyłączonej pompie zamyka otwarty zawór. Jeśli ostatni prawidłowy pomiar wskazuje, że cel został osiągnięty lub przekroczony, cykl kończy się bez uruchomienia silnika. W przeciwnym razie pompa rusza. Otwarcie zaworu podczas pracy zatrzymuje pompę.

Pompa zatrzymuje się, gdy pomiar osiągnie lub przekroczy cel `TargetPressure` w wybranym kierunku. Późniejsze oddalenie się od celu ani ponowne zamknięcie zaworu nie uruchamiają pompy. Potrzebne jest A lub `Pump:1;`.

## 3. Utrzymywanie wartości zadanej

![Sterowanie regulacją z celem ustawionym przez BLE](target.svg)

`automatic` jest aliasem `target_hysteresis`. **Po osiągnięciu celu silnik się zatrzymuje, a regulator pozostaje aktywny.** Pompa może ruszyć ponownie bez naciskania A.

### Kiedy silnik zmienia stan automatycznie?

Poniższe warunki dotyczą `target_hysteresis` przy aktywnym regulatorze, zamkniętym zaworze i dostępnych limitach czasu. **p** oznacza pomiar, **T** cel, a **D** szerokość histerezy.

| Stan silnika | Podciśnienie i cel zerowy (T ≤ 0) | Nadciśnienie (T > 0) |
|---|---|---|
| Pracuje → zatrzymuje się | p ≤ T | p ≥ T |
| Stoi → rusza | p > T + D | p < T − D |
| Bez zmiany | T < p ≤ T + D | T − D ≤ p < T |

Przy celu −500 hPa i histerezie 50 hPa silnik zatrzymuje się przy −500 hPa. Przy −450 hPa nadal stoi. Przy −449 hPa rusza automatycznie. Jeśli ciśnienie wróci do −450 hPa, silnik nadal pracuje.

### Co zmieniają polecenia pilota i BLE?

Ponowne `Pump:1;` przy aktywnej regulacji zachowuje stan silnika w paśmie histerezy oraz historię i wysterowanie PID. Jeżeli ostatni pomiar wskazuje osiągnięcie celu, pracujący silnik zostaje zatrzymany.

Diagram dotyczy także `target_adaptive`. W tym trybie o pracy silnika decyduje [regulator PID](#5-praca-silnika).

- Po wyborze trybu regulacja jest wstrzymana. A lub `Pump:1;` zamyka otwarty zawór i włącza regulację. Jeśli ostatni prawidłowy pomiar wskazuje, że cel został osiągnięty lub przekroczony, silnik pozostaje wyłączony. Dotyczy to także ponownego `Pump:1;`.
- Gdy regulacja jest aktywna, A lub `Pump:0;` wstrzymuje ją również podczas postoju silnika. Samo przekroczenie progu wznowienia już wtedy nie wystarczy do uruchomienia pompy.
- B lub `Valve:0;` otwiera zawór i wyłącza regulację, nawet jeśli silnik już stoi. Samo zamknięcie zaworu nie wznawia pracy. Jedno naciśnięcie A lub `Pump:1;` zamyka zawór i ponownie włącza regulację.

## 4. Utrzymywanie zapamiętanego ciśnienia

![Pompowanie wstępne, zapamiętanie celu i utrzymywanie ciśnienia](current.svg)

Na strzałkach `TargetPressure:T;` oznacza wpisanie wartości **T** w hPa. Zakres celu wynosi od −1000 do +1000 hPa włącznie i obowiązuje także przy zapisie pomiaru.

**Pomiar poza zakresem celu nie zatrzymuje pompowania wstępnego.** Jeśli odczyt czujnika jest prawidłowy, ale wykracza poza ten przedział, próba zapisu przez A lub `Pump:0;` pozostawia stan bez zmian. BLE zwraca `ERR:out_of_range;`. Tak samo odrzucany jest wybór trybu wymagającego zapisu pomiaru lub wpisanie celu poza zakresem. Aby zatrzymać pompę bez zapisu, otwórz zawór przez B lub `Valve:0;`. Awarie czujnika i limity czasu nadal zatrzymują pompę.

**Pompowanie wstępne odbywa się bez celu, z pełną mocą.** A lub `Pump:0;` zapisuje ostatni pomiar i włącza utrzymywanie ciśnienia. Zamiast pomiaru można wybrać konkretną wartość przez BLE, np. `TargetPressure:-350;`.

`TargetPressure;` odczytuje zapisany cel także na postoju. Otwarcie zaworu kasuje cel i pauzę. Odczyt zwraca wtedy `ERR:no_target;`. Wartość `TargetPressure:0;` oznacza prawidłowy cel 0 hPa. Zmiana celu na postoju nie uruchamia silnika. Po otwarciu zaworu i wpisaniu nowego celu zamknięcie zaworu pozwala regulatorowi wznowić pracę według nowego celu.

Udany wybór trybu od razu zapisuje bieżący pomiar jako cel **T**, również przy otwartym zaworze. O kierunku decyduje znak zapisanego celu. Przy ponownym zapisie blisko zera nawet niewielka zmiana pomiaru może zmienić kierunek. Wejście do diagramu następuje po prawej stronie, zależnie od położenia zaworu. Polecenie otwarcia zaworu kasuje cel.

- **Zawór otwarty, brak celu** — A lub `Pump:1;` zamyka zawór i uruchamia pompowanie wstępne z pełną mocą.
- **Zawór otwarty, cel zapisany** — start jest zablokowany. Nawet 0 hPa jest ważnym celem. Polecenie `Valve:0;` kasuje cel również wtedy, gdy zawór jest już otwarty.
- **Zawór zamknięty, brak celu** — A lub `Pump:1;` rozpoczyna pompowanie wstępne z pełną mocą.
- **Pompowanie wstępne** — tylko w tym stanie zatrzymanie przez A lub `Pump:0;` zapisuje nowy cel i uruchamia regulację.
- **Utrzymywanie celu przy zamkniętym zaworze** — A lub `Pump:0;` wprowadza regulator w postój i zachowuje cel, również gdy silnik już stoi. Samoczynne zatrzymanie silnika pozostawia regulację aktywną. Podczas aktywnej regulacji ponowne `Pump:1;` zachowuje cel i bieżące wysterowanie silnika.
- **Postój (pauza regulacji)** — A lub `Pump:1;` wznawia regulację z poprzednim celem. Silnik ruszy dopiero po spełnieniu [warunków regulatora](#5-praca-silnika).
- **Polecenie `Pump:0;` na postoju** — wstrzymuje aktywną regulację. Nie zmienia zapisanego celu ani nie tworzy go, gdy celu brak. Jeżeli po otwarciu zaworu wyślesz ponownie `Pump:0;` przed wpisaniem celu, sterownik zachowa tę nową pauzę także po wpisaniu celu. Zamknij zawór i wznów regulację osobnym poleceniem.

## 5. Praca silnika

Ten diagram uzupełnia grupy 3 i 4. Obowiązuje przy aktywnej regulacji, zamkniętym zaworze i znanym celu, poza pompowaniem wstępnym. Czytaj tylko warunek odpowiadający wybranemu algorytmowi.

![Warunki załączenia i zatrzymania silnika dla histerezy i PID](motor.svg)

| Algorytm | Kiedy silnik rusza | Kiedy się zatrzymuje |
|---|---|---|
| H — oba tryby z histerezą | Błąd **E > D**. | Błąd **E ≤ 0**. |
| PID — oba tryby adaptacyjne | Regulator wylicza dodatnie wypełnienie PWM. | Wypełnienie spada do zera. Przy **E ≤ 0** regulator zawsze zwraca zero. |

Przykład dla histerezy przy **T = −500 hPa** i **D = 50 hPa**. Pompa zatrzyma się przy −500 hPa. Przy −450 hPa nadal stoi, a przy −449 hPa ruszy. Dla **T = +500 hPa** i tej samej histerezy pompa zatrzyma się przy +500 hPa, przy +450 hPa nadal stoi, a przy +449 hPa ruszy.

## Przejścia wspólne i ograniczenia

Diagramy zakładają sprawny czujnik, odblokowane przyciski i dostępny czas pracy. Pomijają powtórzenia poleceń bez zmiany stanu.

- Limity działają już w chwili zapisu przez BLE. `MaxPumping:0;` zatrzymuje pompę bez zmiany położenia zaworu. `MaxSession:0;` dodatkowo otwiera zawór. Zero blokuje daną operację do przywrócenia dodatniego limitu.
- `MaxPumping` zatrzymuje silnik i pozostawia zawór w dotychczasowym położeniu. Przy domyślnej blokadzie ponowny start wymaga zakończenia sesji, czyli zatrzymanej pompy i otwartego zaworu. Przy `PumpTimeoutLatch:0;` zatrzymanie zeruje licznik pompowania.
- Blokada czasu i ręczny postój są niezależne. Zdjęcie blokady przez `PumpTimeoutLatch:0;` nie kasuje pauzy zadanej pilotem lub przez BLE, również w trakcie blokady. Bez pauzy aktywny regulator może wznowić pracę w kolejnym cyklu.
- `MaxSession`, kalibracja i awaria czujnika zatrzymują silnik i otwierają zawór. Po zatrzaśnięciu błędu sterownik blokuje uruchomienie.

[Powrót do README](../README.MD)
