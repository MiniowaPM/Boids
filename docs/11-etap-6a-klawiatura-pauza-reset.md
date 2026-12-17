# 11 — Etap 6a: Sterowanie klawiaturą (Pauza i Reset)

**Cel:** Dodać do [src/main.cpp](../src/main.cpp) obsługę dwóch skrótów klawiszowych:
- **`Spacja`** — przełączanie pauzy symulacji (zatrzymanie obliczeń na GPU przy jednoczesnym dalszym rysowaniu zamrożonego stada),
- **`R`** — natychmiastowy reset stada (ponowne wylosowanie pozycji i prędkości na aktualny rozmiar okna i nadpisanie bufora na GPU),

oraz uniknąć czterech klasycznych pułapek GLFW + Ping-Pong SSBO.

---

## Krok 1: Zrozumienie niezmiennika Ping-Pong SSBO (najważniejsza rzecz!)

Zanim dodasz pauzę, spójrz na obecną kolejność operacji w pętli głównej w `src/main.cpp`:
1. Compute Shader czyta z `ssbo[readIdx]` i zapisuje wynik do `ssbo[writeIdx]`.
2. `glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT)`.
3. Render Pass rysuje z `ssbo[writeIdx]`.
4. `std::swap(readIdx, writeIdx)`.

### Dlaczego to sprawia problem przy pauzie?
Jeśli po prostu owiniesz Compute Shader w `if (!isPaused)`, pojawią się **dwa ukryte błędy**:
- Jeśli `std::swap(readIdx, writeIdx)` zostanie poza `if (!isPaused)` → podczas pauzy będziesz w każdej klatce zamieniać bufor bieżący z buforem sprzed 1 klatki i **boidy zaczną drgać w miejscu**.
- Jeśli przeniesiesz `std::swap` do środka `if (!isPaused)`, ale Render Pass nadal będzie podpinał `ssbo[writeIdx]` → podczas pauzy będziesz rysować **stary bufor** (albo przy pauzie od pierwszej klatki: wyzerowany bufor `ssbo[1]`), a po resecie do `ssbo[readIdx]` nic się nie zmieni na ekranie aż do odpauzowania.

### Rozwiązanie: czysty niezmiennik „`ssbo[readIdx]` zawsze ma aktualny stan”

Wystarczy przestawić **dwie linie** w pętli głównej:
1. Przenieś `std::swap(readIdx, writeIdx)` **bezpośrednio po `glMemoryBarrier(...)`**, czyli **wewnątrz** `if (!isPaused)`.
2. W Render Passie (który działa zawsze — z pauzą i bez) zawsze podpinaj **`ssbo[readIdx]`** do `binding = 0`.

```mermaid
flowchart TD
    A["Początek klatki<br/>ssbo[readIdx] = najnowszy stan"] --> B{"resetRequested?"}
    B -- "Tak" --> C["Wylosuj nowe boidy na CPU<br/>glBufferSubData -> ssbo[readIdx]<br/>resetRequested = false"]
    B -- "Nie" --> D{"!isPaused?"}
    C --> D
    D -- "Tak" --> E["Compute Shader:<br/>readIdx -> writeIdx<br/>glMemoryBarrier<br/>swap(readIdx, writeIdx)"]
    D -- "Nie (PAUZA)" --> F["Pomiń Compute i swap<br/>ssbo[readIdx] bez zmian"]
    E --> G["Render Pass:<br/>zawsze czyta z ssbo[readIdx]"]
    F --> G
```

**Efekt:**
- Bez pauzy działa identycznie jak wcześniej (każda klatka oblicza nowy stan, zamienia indeksy i rysuje ten nowy stan z `ssbo[readIdx]`).
- Podczas pauzy stado stoi idealnie nieruchomo (zero drgań).
- Podczas pauzy możesz nacisnąć **`R`** — reset nadpisuje `ssbo[readIdx]` i od razu widzisz świeżo wylosowane, zamrożone stado!

---

## Krok 2: Wykrywanie pojedynczego wciśnięcia klawisza (*Edge Triggering*)

W `src/main.cpp` klawisz `ESC` sprawdzasz przez `glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS`. Dla `ESC` to wystarcza, bo zamknięcie okna dzieje się raz.

Dla **`Spacji`** (przełącznik `isPaused = !isPaused`) i **`R`** takie sprawdzanie w pętli **nie zadziała poprawnie**: jeśli przytrzymasz Spację przez 0.15 s przy 60 FPS, pętla wykona się ~9 razy i pauza będzie losowo migotać włącz/wyłącz!

Masz **dwa czyste podejścia** (wybierz jedno — **Podejście A** jest bardziej skalowalne na kolejne etapy):

### Podejście A (Zalecane): `glfwSetKeyCallback` + `glfwSetWindowUserPointer`
1. Zdefiniuj małą strukturę stanu wejścia/aplikacji (np. `InputState` albo `AppState`) z dwoma polami:
   - `bool isPaused = false;`
   - `bool resetRequested = false;`
   - *(opcjonalnie)* `bool titleDirty = true;` — flaga do natychmiastowego odświeżenia tytułu okna.
2. Przed pętlą główną podepnij wskaźnik na tę strukturę do okna GLFW:
   - `glfwSetWindowUserPointer(window, &state);`
3. Zarejestruj callback klawiatury:
   - `glfwSetKeyCallback(window, [](GLFWwindow* window, int key, int scancode, int action, int mods) { ... });`
   - *Ważne:* lambda musi mieć pustą listę przechwytującą `[]` (bo GLFW wymaga zwykłego wskaźnika na funkcję w stylu C). Wewnątrz odzyskujesz stan przez `static_cast<AppState*>(glfwGetWindowUserPointer(window))`.
4. Wewnątrz callbacku reaguj **wyłącznie** gdy `action == GLFW_PRESS` (ignoruje to `GLFW_REPEAT` przy przytrzymaniu klawisza i `GLFW_RELEASE` przy puszczeniu):
   - `GLFW_KEY_ESCAPE` → `glfwSetWindowShouldClose(window, GLFW_TRUE);` (możesz przenieść obsługę `ESC` tutaj zamiast odpytywać go w pętli),
   - `GLFW_KEY_SPACE` → odwróć `state->isPaused = !state->isPaused;` i ustaw `state->titleDirty = true;`,
   - `GLFW_KEY_R` → ustaw `state->resetRequested = true;`.

> **Złota zasada:** Wewnątrz callbacku GLFW **nie wywołuj funkcji OpenGL** (takich jak `glBufferSubData`). Callback powinien tylko ustawiać flagę (`resetRequested = true`), a faktyczne losowanie i wysyłanie danych na GPU wykonujesz w jednym, przewidywalnym miejscu w pętli głównej.

### Podejście B (Alternatywa bez callbacku): detekcja zbocza narastającego w pętli
Jeśli wolisz na razie zostać bez `glfwSetWindowUserPointer`:
1. Przed pętlą zadeklaruj `bool spaceWasPressed = false;` i `bool rWasPressed = false;`.
2. W każdej klatce odczytaj bieżący stan: `bool spacePressed = (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS);`.
3. Zareaguj tylko na **zbocze narastające** (klawisz wciśnięty teraz, a niewciśnięty w poprzedniej klatce): `if (spacePressed && !spaceWasPressed)`.
4. Na końcu zapisz `spaceWasPressed = spacePressed;` (i analogicznie dla `R`).

---

## Krok 3: Implementacja Pauzy (`Spacja`)

1. Owiń cały blok **Compute Shader** (od `glUseProgram(computeProgramId)` aż do `glMemoryBarrier(...)` **włącznie z `std::swap(readIdx, writeIdx)`**) w warunek `if (!state.isPaused)`.
2. Blok **Render Pass** zostaje **poza** tym `if`-em, z podpięciem `ssbo[readIdx]` do `binding = 0`.
3. **Sprawdź `deltaTime` i `lastTime`:**
   - `lastTime = currentTime;` **musi** pozostać poza `if (!state.isPaused)` (u Ciebie jest na samym końcu pętli — świetnie, zostaw tak!). Dzięki temu po odpauzowaniu `deltaTime` nadal będzie wynosiło ~1 klatkę zamiast czasu trwania całej pauzy.

---

## Krok 4: Implementacja Resetu (`R`)

1. **Wydziel małą funkcję pomocniczą** (np. `fillRandomBoids(std::vector<Boid>& boids, std::mt19937& rng, float initialSpeed, int fbWidth, int fbHeight)`), żeby uniknąć duplikowania pętli losującej z inicjalizacji przed `while` i z resetu w trakcie działania:
   - Nie trzeba na nowo alokować wektora — jeśli `boids` ma już rozmiar `NUM_BOID`, wystarczy w pętli nadpisać `boids[i] = Boid::randomizeBoid(...)` (albo przy starcie wywołać `boids.clear();` i `push_back` na zarezerwowanej pamięci).
2. **W pętli głównej**, wewnątrz `if (fbWidth > 0 && fbHeight > 0)` i **przed** blokiem Compute Shadera:
   - Sprawdź `if (state.resetRequested)`.
   - Wywołaj funkcję losującą z **aktualnymi** `fbWidth` i `fbHeight` (jeśli w międzyczasie zmieniłeś rozmiar okna, boidy odrodzą się równomiernie na całej nowej planszy!).
   - Wyślij nowe dane do **aktywnego bufora `ssbo[readIdx]`** za pomocą **`glBufferSubData`**:
     - `glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo[readIdx]);`
     - `glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, bufferSize, boids.data());`
     - `glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);`
   - Zresetuj flagę: `state.resetRequested = false;`.

### Dlaczego `glBufferSubData`, a nie `glBufferData`?
- `glBufferData(...)` za każdym razem **dealokuje i na nowo alokuje** pamięć VRAM po stronie sterownika.
- `glBufferSubData(target, offset, size, data)` **nadpisuje istniejący blok pamięci w miejscu** (offset `0`, ten sam rozmiar `bufferSize`), więc jest szybsze i nie powoduje fragmentacji pamięci GPU.
- Nie musisz wysyłać danych do `ssbo[writeIdx]` — dzięki niezmiennikowi z Kroku 1 kolejny Compute Pass i tak w całości nadpisze `ssbo[writeIdx]`.

*(Opcjonalnie: zdecyduj, czy naciśnięcie `R` podczas pauzy ma zostawić symulację zapauzowaną — co jest świetne do oglądania losowego stanu początkowego — czy od razu ustawić `isPaused = false`. Oba zachowania zadziałają poprawnie dzięki niezmiennikowi z Kroku 1).*

---

## Krok 5: Informacja o pauzie w tytule okna (+ optymalizacja `glfwSetWindowTitle`)

Przy okazji warto naprawić drobny detal wydajnościowy z Etapu 5: obecnie `glfwSetWindowTitle` wywołuje się **w każdej klatce**, choć licznik `fps` zmienia się tylko co 0.5 s.

1. Gdy upłynie `0.5 s` (aktualizacja `fps`), ustaw `titleDirty = true;` (a także wtedy, gdy przełączysz `isPaused` w callbacku).
2. Jeśli `titleDirty` jest `true`:
   - zbuduj tytuł: `"BoidsGPU | " + std::to_string(NUM_BOID) + " boids | " + std::to_string(fps) + " FPS"`,
   - jeśli `isPaused == true`, dopisz `" | PAUSED"`,
   - wywołaj `glfwSetWindowTitle(window, title.c_str());`,
   - wyzeruj `titleDirty = false;`.

Dzięki temu tytuł reaguje **natychmiastowo** na naciśnięcie Spacji (bez 0.5 s opóźnienia), a jednocześnie nie męczy systemu Windows dziesiątkami zbędnych wywołań na sekundę.

---

## Krok 6: Checklista testów po implementacji

Po skompilowaniu i uruchomieniu przetestuj dokładnie te 6 scenariuszy:

- [ ] **Spacja zatrzymuje i wznawia ruch:** stado staje w miejscu, a przy ponownym wciśnięciu płynnie leci dalej (bez przeskoku pozycji).
- [ ] **Przytrzymanie Spacji przez 1 sekundę:** pauza przełącza się **dokładnie raz**, nie migocze (test poprawnego `GLFW_PRESS` / zbocza narastającego).
- [ ] **Brak drgań na pauzie:** przyjrzyj się pojedynczym boidom na pauzie — muszą być w 100% nieruchome (test braku zbędnego `std::swap`).
- [ ] **Tytuł okna pokazuje `| PAUSED`:** pojawia się natychmiast po naciśnięciu Spacji i znika od razu po wznowieniu.
- [ ] **Reset (`R`) w trakcie ruchu:** boidy natychmiast rozsypują się równomiernie po całym oknie i zaczynają na nowo formować stada.
- [ ] **Reset (`R`) na pauzie + po zmianie rozmiaru okna:** zmień rozmiar okna, włącz pauzę (`Spacja`), naciśnij `R` — nowe, losowo rozłożone boidy powinny pojawić się **od razu** na całym nowym obszarze okna, mimo że symulacja jest zatrzymana.
- [ ] **Brak błędów w konsoli:** `glDebugCallback` nie wypisuje żadnych ostrzeżeń ani błędów OpenGL.
