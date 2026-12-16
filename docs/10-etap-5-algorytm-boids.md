# 10 — Etap 5: Szczegółowy plan implementacji (Algorytm Boids — 3 reguły Reynoldsa)

**Cel Etapu 5:** Rozbudować `shaders/boid.comp` o właściwą logikę stadną Craiga Reynoldsa (**Separacja**, **Wyrównanie**, **Spójność**), ograniczenia prędkości i siły skrętu, parametry przekazywane w uniformach oraz licznik FPS w tytule okna.

> **Ważna uwaga na start:** W Etapie 4 miałeś `NUM_BOID = 50`. Przy 50 boidach na ekranie `800×600` osobniki rzadko wchodzą w swój promień widzenia — żeby od razu zobaczyć wyraźne stada, fale i wiry, zwiększ `NUM_BOID` na np. **`500`–`1500`** (i zmniejsz `boidSize` do ok. **`5.0f`–`6.0f`**).

---

## Krok 1: Zrozumienie modelu sterowania (*Reynolds Steering Model*)

Najczęstszy problem przy pierwszym podejściu do Boids to „magiczne” wagi (np. `0.0004` vs `15.0`) i uciekanie prędkości w nieskończoność. Rozwiązuje go oryginalny model **siły sterującej Reynoldsa** (*Steering Force*):

Dla dowolnego pożądanego kierunku ruchu $\vec{T}$ (wyznaczonego przez jedną z 3 reguł):
1. Zamieniasz $\vec{T}$ w **pożądaną prędkość** o długości $v_{\max}$:
   $$\vec{v}_{\text{desired}} = \operatorname{normalize}(\vec{T}) \cdot v_{\max}$$
2. Wyznaczasz **siłę sterującą** (różnicę między tym, gdzie chcesz lecieć, a tym, jak lecisz teraz):
   $$\vec{F}_{\text{steer}} = \vec{v}_{\text{desired}} - \vec{v}_{\text{current}}$$
3. Ograniczasz długość siły do `maxForce` (żeby boid nie zawracał w miejscu jak ping-pong, tylko łagodnym łukiem):
   - jeśli `length(steer) > maxForce` → `steer = normalize(steer) * maxForce`.

**Dlaczego to podejście jest najlepsze?**
- Każda z 3 reguł produkuje siłę w **tej samej skali** (od `0` do `maxForce`), więc wagi `separationWeight`, `alignmentWeight`, `cohesionWeight` są prostymi, intuicyjnymi liczbami rzędu **`1.0`–`2.0`**.
- Fizyka mnożona przez `deltaTime` zachowuje się identycznie przy 60 FPS i przy 300 FPS.

W `shaders/boid.comp` warto wydzielić na to małą funkcję pomocniczą GLSL (np. `vec2 computeSteer(vec2 desiredDir, vec2 currentVel)`) — pamiętając o zabezpieczeniu `if (length(desiredDir) < 0.0001) return vec2(0.0);`, aby uniknąć dzielenia przez zero (`NaN`)!

---

## Krok 2: Rozbudowa `shaders/boid.comp` o pętlę po sąsiadach

### Nowe uniformy w `shaders/boid.comp`
Oprócz istniejących (`deltaTime`, `worldSize`, `numBoids`) dodaj parametry symulacji typu `float`:
- `visualRange` — promień widzenia (Wyrównanie i Spójność),
- `protectedRange` — promień strefy osobistej (Separacja, mniejszy niż `visualRange`),
- `separationWeight`, `alignmentWeight`, `cohesionWeight` — wagi trzech reguł,
- `minSpeed`, `maxSpeed` — minimalna i maksymalna prędkość lotu (px/s),
- `maxForce` — maksymalna siła skrętu (px/s²).

### Algorytm wewnątrz `void main()` (krok po kroku)

1. **Strażnik i odczyt bieżącego boida:**
   - Bez zmian: `uint idx = gl_GlobalInvocationID.x; if (idx >= numBoids) return;`
   - `Boid b = boidsIn[idx];`
2. **Przygotowanie akumulatorów (przed pętlą):**
   - `vec2 separationSum = vec2(0.0);` oraz `int closeCount = 0;`
   - `vec2 alignmentSum = vec2(0.0);`
   - `vec2 cohesionSum = vec2(0.0);`
   - `int neighborCount = 0;`
   - Policz raz przed pętlą kwadraty promieni: `visualRangeSq = visualRange * visualRange` i `protectedRangeSq = protectedRange * protectedRange` (unikasz milionów wywołań `sqrt()`!).
3. **Pętla po wszystkich pozostałych boidach (`for (uint j = 0u; j < numBoids; ++j)`):**
   - **Pomiń samego siebie:** `if (j == idx) continue;`
   - Pobierz sąsiada z bufora wejściowego: `Boid other = boidsIn[j];`
   - Policz wektor **od sąsiada do nas**: `vec2 diff = b.position - other.position;`
   - Policz kwadrat odległości: `float distSq = dot(diff, diff);`
   - **Szybkie odrzucenie:** `if (distSq >= visualRangeSq || distSq < 0.00001) continue;`
   - *(Opcjonalnie — Pole widzenia / FOV):*
     - Policz wektor do sąsiada (`-diff`) i iloczyn skalarny z znormalizowaną prędkością bieżącego boida: `dot(forwardDir, normalize(-diff))`.
     - Jeśli wynik jest mniejszy niż np. `-0.5` (co odpowiada kątowi widzenia ~240°, czyli martwej strefie 120° dokładnie za ogonem), pomiń sąsiada (`continue`). Dodaje to ogromnie naturalnego realizmu!
   - **Wyrównanie i Spójność** (dla każdego widocznego sąsiada w `visualRange`):
     - `alignmentSum += other.velocity;`
     - `cohesionSum += other.position;`
     - `neighborCount++;`
   - **Separacja** (tylko jeśli `distSq < protectedRangeSq`):
     - `separationSum += diff / distSq;`
     - `closeCount++;`
     - *Dlaczego `diff / distSq`?* Ponieważ `diff / sqrt(distSq)` to kierunek odpychania, a podzielenie jeszcze raz przez `sqrt(distSq)` daje siłę odwrotnie proporcjonalną do odległości ($1/d$) — im bliżej kolizji, tym silniejszy odruch unikowy!
4. **Złożenie całkowitego przyspieszenia (`vec2 acceleration = vec2(0.0);`):**
   - **Separacja** (jeśli `closeCount > 0`):
     - `acceleration += computeSteer(separationSum, b.velocity) * separationWeight;`
   - **Wyrównanie** (jeśli `neighborCount > 0`):
     - średnia prędkość: `vec2 avgVel = alignmentSum / float(neighborCount);`
     - `acceleration += computeSteer(avgVel, b.velocity) * alignmentWeight;`
   - **Spójność** (jeśli `neighborCount > 0`):
     - środek masy: `vec2 centerOfMass = cohesionSum / float(neighborCount);`
     - wektor do środka masy: `vec2 toCenter = centerOfMass - b.position;`
     - `acceleration += computeSteer(toCenter, b.velocity) * cohesionWeight;`
5. **Granice świata (wybór: miękkie granice vs wrap-around):**
   - Twój obecny **wrap-around** z Etapu 4 nadal zadziała (ale boidy tuż przy prawej krawędzi nie będą „widzieć” sąsiadów tuż za lewą krawędzią).
   - **Zalecane ulepszenie — Miękkie granice (*Soft Bounds*):**
     - Ustal margines np. `margin = 60.0` px i `turnForce = 450.0` px/s².
     - Jeśli `b.position.x < margin` → `acceleration.x += turnForce;` (analogicznie dla `> worldSize.x - margin` odejmij, oraz dla `y`).
     - Jako awaryjne zabezpieczenie przed ucieczką (np. przy gwałtownym zmniejszeniu okna), na samym końcu możesz przyciąć pozycję `clamp(b.position, vec2(0.0), worldSize)`.
     - Efekt: stado pięknie zawraca falami przy ścianach jak ławica ryb w akwarium!
6. **Aktualizacja prędkości i limity (`minSpeed`, `maxSpeed`):**
   - `b.velocity += acceleration * deltaTime;`
   - Policz `float speed = length(b.velocity);`
   - Jeśli `speed > maxSpeed` → przeskaluj długość do `maxSpeed` (`(b.velocity / speed) * maxSpeed`).
   - W przeciwnym razie, jeśli `speed < minSpeed && speed > 0.0001` → podbij długość do `minSpeed`.
   - Jeśli `speed <= 0.0001` → ustaw bezpieczne `vec2(minSpeed, 0.0)`.
7. **Aktualizacja pozycji i zapis:**
   - `b.position += b.velocity * deltaTime;`
   - `boidsOut[idx] = b;`

---

## Krok 3: Dobór sprawdzonych wartości startowych (dla okna `800×600` / `1280×720`)

W `src/main.cpp` warto zebrać parametry w jedną przejrzystą strukturę `SimParams` (ułatwi to podpięcie suwaków w Etapie 6!). Poniższe wartości dają świetny efekt stadny już przy pierwszym uruchomieniu:

| Parametr | Zalecana wartość startowa | Jak wpływa na zachowanie roju |
| :--- | :--- | :--- |
| `NUM_BOID` | `1000` (potem testuj `5000`, `15000`) | Gęstość stada |
| `boidSize` | `6.0f` (dla 5k: `4.5f`) | Czytelność pojedynczych strzałek |
| `visualRange` | `65.0f` px | Za mały → chaos; za duży → jedno wielkie zbite stado |
| `protectedRange` | `22.0f` px | Odstęp między sąsiadami (zawsze `< visualRange`) |
| `separationWeight` | `1.6f` | **Musi być lekko większa niż spójność**, inaczej boidy zleją się w kropki |
| `alignmentWeight` | `1.1f` | Im większa, tym bardziej równoległe, „zdyscyplinowane” strumienie |
| `cohesionWeight` | `1.0f` | Im większa, tym ciaśniejsze klastry i kule |
| `minSpeed` | `120.0f` px/s | Boidy nigdy nie stają w miejscu |
| `maxSpeed` | `240.0f` px/s | Górny limit prędkości |
| `maxForce` | `260.0f` px/s² | Promień skrętu (mniejsza = szersze łuki, większa = ostrzejsze zwroty) |

Pobierz lokalizacje tych uniformów raz przed pętlą `while` przez `glGetUniformLocation(computeProgramId, ...)` i wyślij je w Compute Passie przez `glUniform1f(...)`.

---

## Krok 4: Licznik FPS w tytule okna i testy wydajności

Aby zobaczyć, jak świetnie skaluje się Twój Compute Shader na GPU:
1. Przed pętlą `while` zadeklaruj dwa liczniki: `int frameCount = 0;` oraz `double fpsTimer = 0.0;`.
2. W każdej iteracji pętli dodaj `frameCount++;` i `fpsTimer += (currentTime - lastTime);` *(uwaga: użyj prawdziwego nie-clampowanego kroku czasu, albo prostszej różnicy `currentTime - fpsLastTime`)*.
3. Gdy minie co najmniej `0.5` sekundy:
   - Oblicz `double fps = frameCount / fpsTimer;`
   - Zaktualizuj tytuł okna przez `glfwSetWindowTitle(window, title.c_str())` — np. `"BoidsGPU | 5000 boids | 60 FPS"`.
   - Wyzeruj `frameCount = 0` i `fpsTimer = 0.0`.
4. **Test wydajności:**
   - Z włączonym `glfwSwapInterval(1)` (V-Sync) FPS zatrzyma się na odświeżaniu monitora (np. 60 / 144 Hz).
   - Przetestuj dla `1 000`, `5 000` i `15 000` boidów (a na próbę przestaw na chwilę `glfwSwapInterval(0)`, żeby zobaczyć realny maksymalny FPS Twojego GPU!).

---

## Najczęstsze pułapki w Etapie 5

1. **Wszystkie boidy znikają po 1 sekundzie (ekran pusty!):**
   - Klasyczny **`NaN`** (dzielenie przez zero w `normalize(vec2(0.0))` albo `diff / distSq` dla `distSq == 0`). Gdy choć jeden boid dostanie `NaN` w `position`, to w kolejnej klatce **wszyscy jego sąsiedzi** zarażą się `NaN` i w kilka klatek znika cały rój!
   - **Obrona:** zawsze sprawdzaj `distSq > 0.00001` oraz `length(vec) > 0.0001` przed każdym dzieleniem lub `normalize(...)`!
2. **Boidy w ogóle na siebie nie reagują (lecą jak w Etapie 4):**
   - Sprawdź, czy któryś `glGetUniformLocation(computeProgramId, ...)` nie zwrócił `-1` (literówka w nazwie uniformu między C++ a `boid.comp` — niewysłany `visualRange` ma domyślnie `0.0`!).
3. **Boidy sklejają się w jedną drgającą kulkę:**
   - Za mała `separationWeight` lub `protectedRange` względem `cohesionWeight` — podbij `separationWeight` (np. do `1.8`–`2.2`) albo sprawdź znak `diff` (dla separacji musi wskazywać **OD sąsiada DO nas**: `b.position - other.position`!).
4. **Przy 15 000+ boidów spada FPS:**
   - To naturalna granica naiwnego algorytmu $O(N^2)$ ($15\,000^2 = 225$ milionów iteracji/klatkę!). Zbicie tego do $O(N \cdot k)$ dla 100 000+ boidów to temat opcjonalnego Etapu 7 (*Uniform Grid*).

---

## Kryteria ukończenia Etapu 5 (Definition of Done)

- [ ] Dla `NUM_BOID = 1000` wyraźnie widać organiczne formowanie się podgrup, fal, wspólne zakręcanie i unikanie kolizji.
- [ ] Żadne boidy nie znikają (brak `NaN` nawet po kilku minutach działania symulacji).
- [ ] Parametry reguł są przekazywane z C++ jako uniformy (żaden `glGetUniformLocation` nie zwraca `-1`).
- [ ] Tytuł okna na bieżąco wyświetla liczbę boidów i aktualny FPS.
- [ ] Przetestowałeś skalowanie dla `1 000`, `5 000` i `10 000`+ boidów.
