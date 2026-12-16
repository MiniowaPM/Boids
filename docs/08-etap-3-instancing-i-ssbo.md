# 08 — Etap 3: Szczegółowy plan implementacji (Instanced Rendering + SSBO)

**Cel Etapu 3:** Przejść od 1 statycznego trójkąta do **tysięcy boidów (np. 5 000)** rozmieszczonych w losowych miejscach i obróconych zgodnie ze swoimi wektorami prędkości — rysowanych **jednym poleceniem** `glDrawArraysInstanced`, przy użyciu buforów **SSBO** w pamięci GPU.

> **Ważne:** W tym etapie boidy jeszcze się nie poruszają (fizyka i ruch dojdą w Etapie 4 w Compute Shaderze), ale od razu przygotowujemy **dwa bufory SSBO** (`ssbo[0]` i `ssbo[1]`), żeby infrastruktura Ping-Pong była gotowa na kolejny krok.

---

## Krok 1: Zdefiniuj strukturę `Boid` zgodną z `std430`

Możesz zdefiniować strukturę `Boid` w osobnym nagłówku (np. `include/boid.hpp`) albo tymczasowo u góry `src/main.cpp`.

### Wymagany układ pól (2D)
Struktura powinna składać się wyłącznie z dwóch pól typu `glm::vec2`:
1. `glm::vec2 position` — 8 bajtów (offset `0`),
2. `glm::vec2 velocity` — 8 bajtów (offset `8`).

Łączny rozmiar to dokładnie **16 bajtów** — bez żadnego ukrytego paddingu pomiędzy polami ani na końcu struktury, co zgadza się **1:1** z regułami wyrównania `std430` w GLSL.

### Obowiązkowa siatka bezpieczeństwa
Zaraz pod definicją struktury dodaj sprawdzenie w czasie kompilacji:
- `static_assert(sizeof(Boid) == 16, "Boid must be 16 bytes for std430");`

Jeśli kiedyś przypadkowo dodasz pole i zepsujesz wyrównanie pamięci względem GLSL, kompilator natychmiast Cię zatrzyma zamiast wyświetlać uszkodzony obraz.

---

## Krok 2: Wygeneruj początkowe stado na CPU

Zdefiniuj liczbę boidów jako stałą (np. `constexpr uint32_t NUM_BOIDS = 5000;` — na pierwszy test możesz nawet zacząć od `100`, żeby dokładnie obejrzeć obrót pojedynczych strzałek, a potem zwiększyć do `5000`!).

Do losowania użyj nowoczesnej biblioteki `<random>` (`std::mt19937` + `std::uniform_real_distribution<float>`), unikając starego `rand()`.

W pętli po `N` boidach wypełnij `std::vector<Boid>`:
1. **Pozycja (`position`):**
   - Losowe `x` w zakresie `[0, fbWidth]` oraz `y` w zakresie `[0, fbHeight]` (opcjonalnie z małym marginesem od krawędzi, np. `20` px).
2. **Prędkość / kierunek (`velocity`):**
   - **Pułapka:** Nie losuj osobno `vx` i `vy` z `[-1, 1]`! Łatwo wtedy wylosować wektor bliski `(0, 0)` (ryzyko dzielenia przez zero przy normalizacji) i rozkład kierunków nie jest równomierny (faworyzuje przekątne kwadratu).
   - **Poprawny sposób:** Wylosuj kąt $\theta \in [0, 2\pi)$ i wylicz wektor jednostkowy $(\cos\theta, \sin\theta)$, a następnie pomnóż go przez prędkość startową (np. `120.0f` px/s — gotowe od razu pod Etap 4). Dzięki temu każdy boid ma gwarantowaną niezerową długość prędkości i równomiernie rozłożone kierunki.

---

## Krok 3: Utwórz i zaalokuj dwa bufory SSBO na GPU

W `src/main.cpp` (po `gladLoadGLLoader`, obok konfiguracji VAO/VBO):

1. Zadeklaruj dwa uchwyty buforów oraz indeksy Ping-Pong:
   - `GLuint ssbo[2] = {0, 0};`
   - `int readIdx = 0;` oraz `int writeIdx = 1;` *(w Etapie 3 zawsze rysujesz z `ssbo[readIdx]`)*
2. Wygeneruj oba uchwyty jednym wywołaniem:
   - `glGenBuffers(2, ssbo);`
3. Policz rozmiar bufora w bajtach: `sizeof(Boid) * boids.size()`.
4. **Bufor `ssbo[0]` (dane startowe):**
   - Podepnij: `glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo[0]);`
   - Wyślij wektor `boids` na GPU: `glBufferData(GL_SHADER_STORAGE_BUFFER, bufferSize, boids.data(), GL_DYNAMIC_COPY);`
5. **Bufor `ssbo[1]` (pusty bufor roboczy pod Etap 4):**
   - Podepnij: `glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo[1]);`
   - Zaalokuj ten sam rozmiar bez kopiowania danych: `glBufferData(GL_SHADER_STORAGE_BUFFER, bufferSize, nullptr, GL_DYNAMIC_COPY);`
6. Odepnij gniazdko SSBO dla porządku: `glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);`.
7. **Sprzątanie na końcu `main()`:** dopisz `glDeleteBuffers(2, ssbo);` obok `glDeleteBuffers(1, &vbo);`.

> **Dlaczego `GL_DYNAMIC_COPY`?** Bo docelowo (od Etapu 4) te bufory będą modyfikowane przez GPU (Compute Shader) i odczytywane przez GPU (Vertex Shader), bez udziału CPU.
>
> **Kluczowa różnica — `glBindBuffer` vs `glBindBufferBase`:**
> - `glBindBuffer(GL_SHADER_STORAGE_BUFFER, id)` służy **wyłącznie do operacji CPU** (takich jak `glBufferData`). Shader GLSL **nie widzi** bufora podpiętego w ten sposób.
> - `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, id)` wpina bufor pod **numerowany slot `binding = 0`**, z którego czyta `layout(std430, binding = 0)` w shaderze!

---

## Krok 4: Rozbuduj `shaders/boid.vert` o SSBO, `gl_InstanceID` i obrót 2D

W `shaders/boid.vert` dokonasz **trzech zmian**:

### 4A. Podpięcie bufora SSBO (zamiast `uniform vec2 boidPosition`)
- **Usuń** `uniform vec2 boidPosition;` — każdy boid ma teraz własną pozycję w SSBO.
- **Zostaw** `uniform mat4 projection;` oraz `uniform float boidSize;`.
- **Dodaj** deklarację struktury `Boid` (`vec2 position; vec2 velocity;`) oraz bloku SSBO tylko do odczytu na slocie `0`:
  - `layout(std430, binding = 0) readonly buffer BoidsBuffer { Boid boids[]; };`

### 4B. Odczyt konkretnego boida przez `gl_InstanceID`
Na początku `main()` pobierz dane boida przypisanego do bieżącej instancji z tablicy `boids` pod indeksem `gl_InstanceID`.

### 4C. Kolejność transformacji w `main()` (SRT: Skala → Obrót → Przesunięcie → Projekcja)
1. **Skalowanie** lokalnego wierzchołka wokół `(0, 0)`:
   $$\vec{p}_s = \text{position} \cdot \text{boidSize}$$
2. **Obrót 2D zgodnie z wektorem prędkości $\vec{v} = (v_x, v_y)$:**
   Masz dwa matematycznie równoważne podejścia (wybierz drugie, jeśli chcesz maksymalną wydajność GPU):
   - **Podejście A (klasyczne, z kątem):**
     Policz kąt $\theta = \operatorname{atan}(v_y, v_x)$, następnie $c = \cos\theta$, $s = \sin\theta$, i obróć punkt:
     $$x' = x_s \cdot c - y_s \cdot s, \qquad y' = x_s \cdot s + y_s \cdot c$$
   - **Podejście B (szybsze, bez funkcji trygonometrycznych — polecane!):**
     Znormalizowany wektor prędkości $\hat{d} = \operatorname{normalize}(\vec{v}) = (d_x, d_y)$ **już zawiera** dokładnie wartości $(\cos\theta, \sin\theta)$!
     Wystarczy zabezpieczyć się na wypadek wektora zerowego (gdy `length(vel) > 0.0001`, użyj `normalize(vel)`, inaczej domyślny kierunek `vec2(1.0, 0.0)`) i podstawić bezpośrednio:
     $$x' = x_s \cdot d_x - y_s \cdot d_y, \qquad y' = x_s \cdot d_y + y_s \cdot d_x$$
   - **Dlaczego nie trzeba dodawać ani odejmować $90^\circ$?** Ponieważ w Etapie 2 zaprojektowałeś bazowy trójkąt z dziobem skierowanym wzdłuż `+X` `(1, 0)`. Sprawdź na konkretnym przykładzie liczbowym:
     - Załóżmy, że boid leci pionowo **w górę**, czyli $\hat{d} = (0, 1)$, a `boidSize = 8`:
     - **Dziób** `(8, 0)` → $x' = 8\cdot 0 - 0\cdot 1 = 0$, $y' = 8\cdot 1 + 0\cdot 0 = +8$ → trafia w `(0, +8)` (patrzy w górę!).
     - **Lewe skrzydło** `(-4.8, +4)` → $x' = -4.8\cdot 0 - 4\cdot 1 = -4$, $y' = -4.8\cdot 1 + 4\cdot 0 = -4.8$ → trafia w `(-4, -4.8)` (po lewej stronie z tyłu!).
3. **Przesunięcie** do pozycji boida w świecie:
   $$\vec{p}_{\text{world}} = \vec{p}_{\text{rot}} + \text{boid.position}$$
4. **Projekcja:**
   `gl_Position = projection * vec4(worldPos, 0.0, 1.0);`

---

## Krok 5: Zaktualizuj pętlę renderowania w `src/main.cpp`

1. **Usuń obsługę starego uniformu `boidPosition`:**
   - Usuń `glGetUniformLocation(programId, "boidPosition")` oraz `glUniform2f(boidPositionId, ...)`.
   - *(Gdybyś je zostawił, `boidPositionId` wynosiłoby `-1`.)*
2. **Zmniejsz `boidSize`:**
   - Zmień `30.0f` na mniejszą wartość, np. **`6.0f`–`8.0f`** (przy 5 000 boidów o rozmiarze 30 px w oknie `800×600` cały ekran zlałby się w jednolity cyjanowy prostokąt!).
3. **Podepnij SSBO przed rysowaniem:**
   - Po `glUseProgram(programId)` wywołaj:
     `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo[readIdx]);`
   - Slot `0` musi odpowiadać `binding = 0` z `boid.vert`.
4. **Zmień wywołanie rysowania na Instancing:**
   - Zamień `glDrawArrays(GL_TRIANGLES, 0, 3);` na:
     `glDrawArraysInstanced(GL_TRIANGLES, 0, 3, static_cast<GLsizei>(NUM_BOIDS));`

---

## Najczęstsze pułapki w Etapie 3 (gdy coś wygląda dziwnie)

1. **Cały ekran jest jednolicie cyjanowy:** `boidSize` nadal wynosi `30.0f` przy tysiącach boidów — zmniejsz do `5.0f`–`8.0f` (albo najpierw przetestuj na `NUM_BOIDS = 50`).
2. **Wszystkie boidy są w lewym dolnym rogu `(0, 0)` albo ekran jest pusty:**
   - Sprawdź, czy wywołałeś `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo[readIdx])` z właściwym numerem slotu (`0`).
   - Sprawdź, czy nie użyłeś `glBindBuffer` zamiast `glBindBufferBase` przed rysowaniem (`glBindBuffer` NIE przypina bufora do numerowanego slotu `binding = 0` w shaderze!).
3. **Boidy wyglądają na „zgniecione” albo w złym miejscu:** Sprawdź kolejność operacji w `boid.vert` — musi być **Skala → Obrót → Przesunięcie** (nigdy Przesunięcie przed Obrotem, bo wtedy obracałbyś cały rój wokół rogu `(0, 0)` ekranu!).
4. **Drobiazg przy rozciąganiu okna:** Boidy zostały wygenerowane w obszarze początkowym (`800×600`), więc po powiększeniu okna zostaną w lewej dolnej ćwiartce — to zupełnie normalne w Etapie 3; od Etapu 4 Compute Shader będzie znał bieżący rozmiar świata i boidy rozlecą się po całym oknie.

---

## Kryteria ukończenia Etapu 3 (Definition of Done)

- [ ] Struktura `Boid` ma `static_assert(sizeof(Boid) == 16)` i projekt kompiluje się bez ostrzeżeń/błędów.
- [ ] Dla testu `NUM_BOIDS = 50` wyraźnie widać 50 małych trójkątów w różnych miejscach, skierowanych w **różne strony** (dzioby nie patrzą już wszystkie w prawo!).
- [ ] Po zwiększeniu do `NUM_BOIDS = 5000` (z `boidSize` ok. `5.0f`–`7.0f`) cały rój rysuje się płynnie jednym wywołaniem `glDrawArraysInstanced` bez żadnych błędów w `glDebugCallback`.
- [ ] Oba bufory SSBO (`ssbo[0]`, `ssbo[1]`) są zaalokowane i poprawnie usuwane przez `glDeleteBuffers(2, ssbo)` przy zamykaniu okna.
