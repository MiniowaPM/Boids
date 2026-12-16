# 09 — Etap 4: Szczegółowy plan implementacji (Compute Shader + ruch + Ping-Pong SSBO)

**Cel Etapu 4:** Ożywić boidy na GPU! Tworzymy pierwszy **Compute Shader** (`shaders/boids.comp`), który w każdej klatce równolegle aktualizuje pozycje wszystkich boidów, pilnuje granic ekranu i wykorzystuje **Ping-Pong SSBO** oraz barierę pamięci `glMemoryBarrier`.

> **Efekt na koniec etapu:** 50 (a następnie 5 000) boidów płynnie lata po ekranie w 60 FPS, obracając dzioby dokładnie w kierunku zakrętu (gdy użyjesz miękkich granic świata), całkowicie bez udziału CPU w fizyce. Reguły stadne Reynoldsa dopiszemy w Etapie 5.

---

## Krok 1: Utwórz Compute Shader `shaders/boids.comp`

Dodaj nowy plik `shaders/boids.comp`. Będzie to osobny program GPU (niełączy się z `boid.vert`/`boid.frag`).

### Elementy pliku `shaders/boids.comp` (od góry do dołu):
1. **Wersja GLSL i rozmiar grupy roboczej:**
   - Pierwsza linia: `#version 430 core`
   - Rozmiar grupy roboczej (*workgroup*): `layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;` *(256 wątków w grupie to optymalny, uniwersalny standard dla kart NVIDIA/AMD/Intel).*
2. **Struktura `Boid`:**
   - Identyczna jak w `boid.vert` i `include/boid.hpp`: `vec2 position; vec2 velocity;` (16 bajtów w `std430`).
3. **Dwa bufory SSBO (Ping-Pong):**
   - Slot `0` (wejście — tylko odczyt): `layout(std430, binding = 0) readonly buffer BoidsIn { Boid boidsIn[]; };`
   - Slot `1` (wyjście — tylko zapis): `layout(std430, binding = 1) writeonly buffer BoidsOut { Boid boidsOut[]; };`
4. **Uniformy:**
   - `uniform float deltaTime;` — czas trwania ostatniej klatki w sekundach,
   - `uniform vec2 worldSize;` — aktualna szerokość i wysokość okna (`fbWidth`, `fbHeight`),
   - `uniform uint numBoids;` — łączna liczba boidów (potrzebna do strażnika zakresu!).

### Logika wewnątrz `void main()` (5 kroków):
1. **Indeks wątku i OBOWIĄZKOWY strażnik zakresu:**
   - Pobierz globalny numer wątku: `uint idx = gl_GlobalInvocationID.x;`
   - Zatrzymaj nadmiarowe wątki: `if (idx >= numBoids) return;`
   - *Dlaczego to krytyczne?* Dla `50` boidów uruchamiamy 1 grupę = `256` wątków. Wątki `50..255` nie mają odpowiadających boidów — bez strażnika zapisałyby poza końcem bufora SSBO!
2. **Odczyt stanu z wejścia:**
   - Pobierz lokalną kopię: `Boid b = boidsIn[idx];`
3. **Obsługa granic świata (`worldSize`) — wybierz jedną z 2 opcji:**
   - **Opcja A — Miękkie granice (*Soft Bounds*, ZALECANA pod Etap 5!):**
     - Zdefiniuj margines od krawędzi (np. `margin = 60.0` px) oraz siłę zawracania (np. `turnFactor = 350.0` px/s²).
     - Jeśli `b.position.x < margin` → przyspieszaj w prawo (`b.velocity.x += turnFactor * deltaTime`).
     - Jeśli `b.position.x > worldSize.x - margin` → przyspieszaj w lewo (`b.velocity.x -= turnFactor * deltaTime`).
     - Analogicznie dla osi Y (`< margin` dodaje do `velocity.y`, `> worldSize.y - margin` odejmuje).
     - **Ważne:** Po zmianie `b.velocity` znormalizuj lub przytnij jego długość do ustalonego przedziału prędkości (np. `minSpeed = 100.0`, `maxSpeed = 200.0`), inaczej wielokrotne odbicia rozpędzą boidy w nieskończoność!
     - *Bonus wizualny:* od razu zobaczysz, jak `boid.vert` płynnie obraca dzioby trójkątów podczas łagodnego zakręcania przy ścianach!
   - **Opcja B — Zawijanie ekranu (*Wrap-Around*, prostsza na pierwszy test):**
     - Jeśli `b.position.x < 0.0`, dodaj `worldSize.x`; jeśli `> worldSize.x`, odejmij `worldSize.x` (i analogicznie dla `y`).
     - *(Uwaga: w Etapie 5 miękkie ściany wyglądają naturalniej i są prostsze do połączenia z sąsiedztwem boidów.)*
4. **Całkowanie ruchu (krok Eulera):**
   $$\vec{p}_{\text{new}} = \vec{p} + \vec{v} \cdot \Delta t$$
   Czyli `b.position += b.velocity * deltaTime;`.
5. **Zapis do bufora wyjściowego:**
   - `boidsOut[idx] = b;` (każdy wątek zapisuje wyłącznie swój indeks `idx` — zero wyścigów danych!).

---

## Krok 2: Załaduj, skompiluj i zlinkuj `computeProgramId` w `src/main.cpp`

Twoja klasa `shader` jest już w 100% gotowa na Compute Shader!

1. Zaraz obok kompilacji programu graficznego (`programId`):
   - Wczytaj źródło: `shader::loadShaderSource(std::string(SHADER_DIR) + "/boids.comp")`.
   - Skompiluj: `GLuint computeShaderId = shader::compileComputeShader(computeShaderString);`.
   - Zlinkuj Twoją istniejącą metodą: `GLuint computeProgramId = shader::linkProgram({ computeShaderId });`.
   - Sprawdź `if (computeProgramId == 0)` — w razie błędu usuń `programId`, okno i zakończ z kodem `-1`.
2. Pobierz lokalizacje 3 uniformów z **`computeProgramId`** (nie z `programId`!):
   - `glGetUniformLocation(computeProgramId, "deltaTime")`
   - `glGetUniformLocation(computeProgramId, "worldSize")`
   - `glGetUniformLocation(computeProgramId, "numBoids")`
3. **Sprzątanie na końcu `main()`:** dopisz `glDeleteProgram(computeProgramId);` obok `glDeleteProgram(programId);`.

---

## Krok 3: Prędkość startowa i bezpieczne obliczanie `deltaTime`

1. **Podnieś prędkość początkową boidów:**
   - W `src/main.cpp` masz obecnie `initialSpeed = 10` (`10` px/s to bardzo wolne pełzanie — przelecenie okna `800` px trwałoby 80 sekund!).
   - Zmień na np. **`150.0f`** px/s (albo `180.0f`), żeby ruch był wyraźny i płynny.
2. **Pomiar czasu klatki (`deltaTime`):**
   - Przed pętlą `while` zapisz: `double lastTime = glfwGetTime();`.
   - Na samym początku pętli `while`:
     - Pobierz `double currentTime = glfwGetTime();`.
     - Policz `float deltaTime = static_cast<float>(currentTime - lastTime);`.
     - Zaktualizuj `lastTime = currentTime;`.
   - **Obowiązkowe zabezpieczenie przed skokiem czasu (clamp):**
     - Gdy chwycisz i przesuniesz okno myszą w Windows (albo zatrzymasz na breakpoincie), `deltaTime` może wynieść np. `1.5` sekundy — boidy przeskoczą wtedy nagle poza ekran!
     - Ogranicz górny limit: `if (deltaTime > 0.05f) deltaTime = 0.05f;` (maksymalny krok fizyki = 50 ms).

---

## Krok 4: Dodaj Compute Pass, barierę pamięci i Ping-Pong Swap w pętli `while`

Wewnątrz `if (fbWidth > 0 && fbHeight > 0)` wykonaj dokładnie **3 fazy w tej kolejności**:

### Faza 1 — Compute Pass (symulacja fizyki na GPU)
1. Aktywuj program obliczeniowy: `glUseProgram(computeProgramId);`
2. Podepnij oba bufory SSBO pod odpowiednie sloty z `boids.comp`:
   - `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo[readIdx]);` *(wejście `BoidsIn`)*
   - `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, ssbo[writeIdx]);` *(wyjście `BoidsOut`)*
3. Wyślij 3 uniformy:
   - `glUniform1f(dtLoc, deltaTime);`
   - `glUniform2f(worldSizeLoc, static_cast<float>(fbWidth), static_cast<float>(fbHeight));`
   - `glUniform1ui(numBoidsLoc, static_cast<GLuint>(NUM_BOID));` *(**uwaga:** `glUniform1ui`, ponieważ w GLSL zmienna ma typ `uint`, a nie `int`!)*
4. Oblicz liczbę grup roboczych (zaokrąglenie w górę) i uruchom obliczenia:
   - `GLuint numGroups = (static_cast<GLuint>(NUM_BOID) + 255) / 256;`
   - `glDispatchCompute(numGroups, 1, 1);`
5. **Bariera pamięci (KRYTYCZNA):**
   - `glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);`
   - Wymusza zakończenie wszystkich zapisów do `ssbo[writeIdx]`, zanim Render Pass zacznie z niego czytać.

### Faza 2 — Render Pass (rysowanie ze świeżo policzonego bufora!)
1. Aktywuj program graficzny: `glUseProgram(programId);`
2. **ZMIANA WZGLĘDEM ETAPU 3:** Podepnij pod slot `0` nowo policzony bufor **`ssbo[writeIdx]`** (zamiast `ssbo[readIdx]`):
   - `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo[writeIdx]);`
3. Reszta Render Passa bez zmian: uniformy `projection`, `boidSize`, `boidColor`, `glBindVertexArray(vao)` i `glDrawArraysInstanced(...)`.

### Faza 3 — Zamiana buforów (Ping-Pong Swap)
- Na końcu bloku (po rysowaniu) zamień indeksy miejscami: `std::swap(readIdx, writeIdx);` *(dołącz `<utility>` jeśli jeszcze go nie ma)*.
- Dzięki temu w następnej klatce bufor `writeIdx` (ze świeżymi pozycjami) stanie się wejściem `readIdx`!

---

## Najczęstsze pułapki w Etapie 4 (checklista diagnostyczna)

1. **Błąd w `glDebugCallback`: `GL_INVALID_OPERATION` na `glUniform*`:**
   - Użyłeś `glUniform1i` zamiast **`glUniform1ui`** dla `uniform uint numBoids;`, **albo** wysłałeś uniform zanim przełączyłeś aktywny program przez `glUseProgram(computeProgramId)`.
2. **Boidy stoją w miejscu (jak w Etapie 3):**
   - Zapomniane `std::swap(readIdx, writeIdx);` (wtedy w kółko czytasz ten sam początkowy `ssbo[0]` i liczysz zawsze tylko 1 klatkę naprzód!),
   - albo zapomniana aktualizacja `lastTime = currentTime;` (lub `deltaTime` równe `0`),
   - albo Render Pass nadal rysuje ze starego `ssbo[readIdx]`.
3. **Boidy natychmiast wylatują za ekran i znikają:**
   - Odwrotny znak w warunku granic (`-= turnFactor` zamiast `+=` przy lewej/dolnej krawędzi!),
   - albo brak ograniczenia maksymalnej prędkości przy miękkich granicach.
4. **Brak płynnego zakręcania / boidy „szarpią”:**
   - Sprawdź, czy używasz `glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT)` dokładnie pomiędzy `glDispatchCompute` a `glDrawArraysInstanced`.

---

## Kryteria ukończenia Etapu 4 (Definition of Done)

- [ ] `shaders/boids.comp` kompiluje się i linkuje czysto (zero błędów w konsoli i `glDebugCallback`).
- [ ] 50 boidów płynnie lata po całym oknie i ładnie zawraca przy krawędziach (lub zawija się przez krawędzie), obracając dzioby w kierunku lotu.
- [ ] Zmiana rozmiaru okna dynamicznie powiększa/zmniejsza obszar, po którym latają boidy (dzięki uniformowi `worldSize`).
- [ ] Po zwiększeniu `NUM_BOID` do `5000` (i zmniejszeniu `boidSize` do ok. `5.0f`–`6.0f`) cały rój lata płynnie bez spadków klatek.
- [ ] Przesunięcie okna myszą nie powoduje „wystrzelenia” boidów poza ekran (działa clamp na `deltaTime`).
