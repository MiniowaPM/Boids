# 12 — Etap 6b: Interfejs GUI z Dear ImGui

**Cel:** Zintegrować bibliotekę **Dear ImGui** z projektem BoidsGPU (CMake + GLFW + OpenGL 4.3) i stworzyć panel sterowania umożliwiający strojenie wszystkich parametrów z `SimParams` oraz kontrolowanie stanu symulacji (`AppState`) na żywo — bez restartowania aplikacji.

> Dokument jest rozwinięciem punktu **Etap 6 — Dear ImGui** z [03-plan-implementacji.md](./03-plan-implementacji.md) i bazuje na architekturze po Etapie 6a (`SimParams`, `AppState`, `glfwSetKeyCallback`, niezmiennik Ping-Pong SSBO).

---

## Przegląd architektury i kolejności w klatce

Dear ImGui działa w trybie **Immediate Mode** — w każdej klatce opisujesz widgety od nowa, a na końcu klatki backend OpenGL rysuje wygenerowane trójkąty UI jako osobną warstwę **na wierzchu** sceny z boidami.

```mermaid
flowchart TD
    A["Początek klatki<br/>glfwPollEvents() + pomiar czasu"] --> B["Start klatki ImGui<br/>OpenGL3_NewFrame -> Glfw_NewFrame -> NewFrame"]
    B --> C["Definicja panelu UI<br/>suwaki zmieniają params / appState"]
    C --> D["glClear(GL_COLOR_BUFFER_BIT)"]
    D --> E{"fbWidth > 0 && fbHeight > 0?"}
    E -- "Tak" --> F["Reset (jeśli resetRequested)<br/>Compute Shader (jeśli !isPaused)<br/>Render Pass boidów (z ssbo[readIdx])"]
    E -- "Nie (zminimalizowane)" --> G["Pomiń symulację i rysowanie boidów"]
    F --> H["ImGui::Render()<br/>(zawsze parowane z NewFrame!)"]
    G --> H
    H --> I{"fbWidth > 0 && fbHeight > 0?"}
    I -- "Tak" --> J["ImGui_ImplOpenGL3_RenderDrawData(...)<br/>(rysuje UI na wierzchu boidów)"]
    I -- "Nie" --> K["Pomiń rysowanie UI"]
    J --> L["glfwSwapBuffers(window)"]
    K --> L
```

**Dlaczego taka kolejność?**
1. Widgety modyfikują `SimParams` i `AppState` **przed** Compute Shaderem i Render Passem, więc każda zmiana suwaka lub kliknięcie „Reset” działa w **tej samej klatce** (bez opóźnienia o 1 klatkę).
2. `ImGui_ImplOpenGL3_RenderDrawData` wykonuje się **po** `glDrawArraysInstanced`, dzięki czemu panel zawsze jest widoczny na wierzchu stada.
3. `ImGui::NewFrame()` i `ImGui::Render()` są **zawsze sparowane**, nawet gdy okno jest zminimalizowane (`fbWidth == 0`), co zapobiega asercjom ImGui.

---

## Krok 1: Dodanie Dear ImGui do `CMakeLists.txt`

### Ważna pułapka: Dear ImGui nie posiada własnego `CMakeLists.txt`
W przeciwieństwie do GLFW i GLM, oficjalne repozytorium `ocornut/imgui` celowo nie dostarcza pliku `CMakeLists.txt`. Samo `FetchContent_MakeAvailable(imgui)` pobierze źródła do katalogu `${imgui_SOURCE_DIR}`, ale nie utworzy żadnego targetu do zlinkowania — musisz zdefiniować statyczną bibliotekę `imgui` ręcznie.

### Co zrobić w `CMakeLists.txt`:
1. **Pobierz źródła przez `FetchContent`** (analogicznie do `glfw` i `glm`):
   - repozytorium: `https://github.com/ocornut/imgui.git`,
   - konkretny stabilny tag (np. `v1.91.8` lub nowszy tag `v1.91.x` — unikaj gałęzi `master`, by build był powtarzalny),
   - wywołaj `FetchContent_MakeAvailable(imgui)` — po tym wywołaniu dostępna jest zmienna `${imgui_SOURCE_DIR}`.
2. **Utwórz target `add_library(imgui STATIC ...)`** z dokładnie **6 plikami źródłowymi** (4 rdzeniowe + 2 backendy):
   - `${imgui_SOURCE_DIR}/imgui.cpp`
   - `${imgui_SOURCE_DIR}/imgui_draw.cpp`
   - `${imgui_SOURCE_DIR}/imgui_tables.cpp`
   - `${imgui_SOURCE_DIR}/imgui_widgets.cpp`
   - `${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp`
   - `${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp`
   - *(opcjonalnie na czas nauki)* `${imgui_SOURCE_DIR}/imgui_demo.cpp` — pozwala podejrzeć wbudowane okno demo wszystkich widgetów (`ImGui::ShowDemoWindow()`).
3. **Dodaj katalogi nagłówków dla targetu `imgui`** (`target_include_directories(imgui PUBLIC ...)`):
   - `${imgui_SOURCE_DIR}` (dla `#include <imgui.h>`),
   - `${imgui_SOURCE_DIR}/backends` (dla `#include <imgui_impl_glfw.h>` oraz `#include <imgui_impl_opengl3.h>`).
4. **Podlinkuj zależności:**
   - `target_link_libraries(imgui PUBLIC glfw)` — backend GLFW potrzebuje nagłówków GLFW,
   - dopisz `imgui` do `target_link_libraries(boids PRIVATE ...)` w głównym celu wykonywalnym.

> **Wskazówka o GLAD vs ImGui:** Backend `imgui_impl_opengl3.cpp` od wersji 1.84+ posiada własny, lekki loader OpenGL (`imgui_impl_opengl3_loader.h`), który nie koliduje z GLAD-em i działa z OpenGL 4.3 od razu po wywołaniu `ImGui_ImplOpenGL3_Init`. Nie musisz definiować dodatkowych makr loadera.

---

## Krok 2: Wydzielenie modułu GUI (opcjonalnie, ale zalecane)

`src/main.cpp` ma już niemal 280 linii. Aby utrzymać porządek spójny z podziałem na `shader.hpp/cpp` i `boid.hpp/cpp`, warto wydzielić kod interfejsu do osobnego modułu:
- `include/gui.hpp`
- `src/gui.cpp` (pamiętaj o dopisaniu `src/gui.cpp` do `add_executable(boids ...)` w `CMakeLists.txt`).

Proponowany, minimalistyczny zestaw funkcji w przestrzeni nazw `gui`:
- `gui::init(GLFWwindow* window)` — tworzenie kontekstu i inicjalizacja backendów GLFW + OpenGL3.
- `gui::beginFrame()` — rozpoczęcie nowej klatki ImGui.
- `gui::drawControlPanel(SimParams& params, AppState& state, int fps, int numBoids, int fbWidth, int fbHeight)` — opis wszystkich sekcji i suwaków.
- `gui::endFrame(bool renderDrawData)` — wywołanie `ImGui::Render()` oraz warunkowo `ImGui_ImplOpenGL3_RenderDrawData(...)`.
- `gui::shutdown()` — bezpieczne zwolnienie zasobów ImGui.

---

## Krok 3: Inicjalizacja, kolejność callbacków GLFW i zamykanie

### Krytyczna pułapka nr 1: Kolejność rejestracji callbacków GLFW (*Callback Chaining*)
W `src/main.cpp` rejestrujesz obecnie własne callbacki:
- `glfwSetFramebufferSizeCallback(window, ...)`
- `glfwSetKeyCallback(window, ...)`

Gdy wywołujesz `ImGui_ImplGlfw_InitForOpenGL(window, true)` z drugim parametrem `install_callbacks = true`:
- ImGui **zapamiętuje dotychczas zarejestrowane callbacki GLFW**, instaluje własne i automatycznie przekazuje zdarzenia dalej (łańcuchowanie / *chaining*).
- **Jeśli zarejestrujesz `glfwSetKeyCallback` DOPIERO PO inicjalizacji ImGui, nadpiszesz callback ImGui** — przestanie działać wpisywanie wartości z klawiatury w polach tekstowych i suwakach!

**Zasada:** Najpierw ustaw `glfwSetWindowUserPointer` oraz **wszystkie własne callbacki GLFW** (`glfwSetFramebufferSizeCallback`, `glfwSetKeyCallback`, a w przyszłości callbacki myszy), a **dopiero potem** zainicjalizuj ImGui.

### Sekwencja inicjalizacji (po `gladLoadGLLoader` i po callbackach GLFW):
1. `IMGUI_CHECKVERSION();`
2. `ImGui::CreateContext();`
3. Opcjonalnie ustaw motyw kolorystyczny: `ImGui::StyleColorsDark();` (dobrze komponuje się z ciemnym tłem `glClearColor(0.06f, 0.09f, 0.15f, 1.0f)`).
4. `ImGui_ImplGlfw_InitForOpenGL(window, true);`
5. `ImGui_ImplOpenGL3_Init("#version 430");` — łańcuch GLSL powinien odpowiadać wersji kontekstu OpenGL 4.3.

### Krytyczna pułapka nr 2: Kolejność zamykania (`shutdown`)
Zamykanie ImGui **musi** nastąpić **przed** `glfwDestroyWindow(window)` i `glfwTerminate()` — backend OpenGL3 zwalnia wtedy własne bufory VBO/VAO, shadery i teksturę atlasu czcionek, co wymaga aktywnego kontekstu OpenGL:
1. `ImGui_ImplOpenGL3_Shutdown();`
2. `ImGui_ImplGlfw_Shutdown();`
3. `ImGui::DestroyContext();`
4. Dopiero potem `glDelete...`, `glfwDestroyWindow(window)`, `glfwTerminate()`.

---

## Krok 4: Integracja z wejściem (klawiatura i przyszła mysz)

W Dear ImGui kliknięcie suwaka z przytrzymanym `Ctrl` pozwala ręcznie wpisać wartość z klawiatury. Jeśli wtedy naciśniesz `Spację` lub `R`, symulacja nie powinna w tle się zapauzować ani zresetować.

### Co zmienić w `glfwSetKeyCallback`:
1. Pobierz `ImGuiIO& io = ImGui::GetIO();`.
2. Jeśli `io.WantCaptureKeyboard` jest `true` — przerwij obsługę skrótów symulacji (`Spacja`, `R`), oddając klawiaturę do ImGui.
   - Przemyśl zachowanie klawisza `ESC`: jeśli chcesz, aby `ESC` najpierw anulował edycję pola w ImGui (zamiast zamykać całe okno), sprawdź `io.WantCaptureKeyboard` również przed `GLFW_KEY_ESCAPE`.
3. **Na przyszłość (Etap 6 — interakcja z myszą):** gdy dodasz przyciąganie/odstraszanie myszą, w obsłudze kliknięć/ruchu myszy zawsze sprawdzaj `if (ImGui::GetIO().WantCaptureMouse) return;` — dzięki temu przesuwanie suwaków w panelu nie będzie jednocześnie przyciągać boidów pod oknem GUI.

---

## Krok 5: Integracja z pętlą główną w `src/main.cpp`

1. **Opcjonalna poprawka kolejności `glfwPollEvents()`:** Obecnie `glfwPollEvents()` jest na samym końcu pętli `while`. Przeniesienie go na sam początek pętli (przed `ImGui_ImplGlfw_NewFrame()`) sprawia, że ImGui i symulacja przetwarzają świeże zdarzenia z bieżącej klatki z minimalnym opóźnieniem.
2. **Początek klatki ImGui:** wywołaj w tej dokładnej kolejności:
   - `ImGui_ImplOpenGL3_NewFrame();`
   - `ImGui_ImplGlfw_NewFrame();`
   - `ImGui::NewFrame();`
3. **Zbudowanie panelu UI:** wywołaj funkcję rysującą okno panelu (szczegóły w Kroku 6) — zaktualizuje ona `params` i `appState` przed wysłaniem uniformów do shaderów.
4. **Symulacja i renderowanie boidów:** pozostaje dokładnie tak jak po Etapie 6a (Compute Shader tylko gdy `!appState.isPaused`, Render Pass zawsze z `ssbo[readIdx]`).
5. **Zakończenie klatki ImGui (po `glDrawArraysInstanced`, przed `glfwSwapBuffers`):**
   - zawsze wywołaj `ImGui::Render();` (poza `if (fbWidth > 0 && fbHeight > 0)` lub na końcu klatki, aby każdemu `NewFrame()` odpowiadało `Render()`),
   - gdy `fbWidth > 0 && fbHeight > 0`, wywołaj `ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());`.

---

## Krok 6: Projekt panelu sterowania (mapowanie `SimParams` i `AppState`)

Wszystkie parametry symulacji masz już czysto zebrane w [include/sim_params.hpp](../include/sim_params.hpp) oraz [include/app_state.hpp](../include/app_state.hpp). Pogrupuj je w panelu logicznie przy pomocy nagłówków (`ImGui::SeparatorText("...")` lub `ImGui::CollapsingHeader("...")`):

### 1. Sekcja **Statystyki**
- Liczba boidów (`numBoids`),
- Aktualne FPS oraz czas klatki w milisekundach (`1000.0f / io.Framerate` lub własny licznik `fps`),
- Rozdzielczość obszaru roboczego (`fbWidth x fbHeight`),
- Status symulacji (`DZIAŁA` / `PAUZA`).

### 2. Sekcja **Sterowanie symulacją** (`AppState`)
- Przycisk `Pauza` / `Wznów` (etykieta zależna od `appState.isPaused`) — odwraca `appState.isPaused` i ustawia `appState.titleDirty = true`.
- Przycisk `Reset stada` (możesz ustawić obok za pomocą `ImGui::SameLine()`) — ustawia `appState.resetRequested = true`.
- Przycisk `Przywróć domyślne` — przypisuje `params = SimParams{};` (działa od ręki, bo pola w `SimParams` mają wartości domyślne!).
- *(Opcjonalnie)* Skrót klawiszowy np. **`H`** albo **`Tab`** do ukrywania/pokazywania panelu (pole `bool showGui = true;` w `AppState`), aby można było podziwiać stado na pełnym ekranie.

### 3. Sekcja **Reguły Reynoldsa i percepcja** (`SimParams`)
| Pole w `SimParams` | Widget ImGui | Sugerowany zakres | Uwagi / niezmienniki |
| :--- | :--- | :--- | :--- |
| `visualRange` | `ImGui::SliderFloat` | `10.0f` – `200.0f` | Zasięg widzenia sąsiadów |
| `protectedRange` | `ImGui::SliderFloat` | `5.0f` – `100.0f` | **Niezmiennik:** `protectedRange <= visualRange` |
| `separationWeight` | `ImGui::SliderFloat` | `0.0f` – `5.0f` | Siła unikania zderzeń |
| `alignmentWeight` | `ImGui::SliderFloat` | `0.0f` – `5.0f` | Siła wyrównania kierunku |
| `cohesionWeight` | `ImGui::SliderFloat` | `0.0f` – `5.0f` | Siła dążenia do środka masy |

### 4. Sekcja **Fizyka lotu** (`SimParams`)
| Pole w `SimParams` | Widget ImGui | Sugerowany zakres | Uwagi / niezmienniki |
| :--- | :--- | :--- | :--- |
| `minSpeed` | `ImGui::SliderFloat` | `10.0f` – `500.0f` | **Niezmiennik:** `minSpeed <= maxSpeed` |
| `maxSpeed` | `ImGui::SliderFloat` | `20.0f` – `600.0f` | **Niezmiennik:** `maxSpeed >= minSpeed` |
| `maxSteeringForce` | `ImGui::SliderFloat` | `20.0f` – `1000.0f` | Maksymalne przyspieszenie skrętu |
| `initialSpeed` | `ImGui::SliderFloat` | `10.0f` – `500.0f` | Działa przy następnym resecie (warto dodać dopisek lub tooltip) |

### 5. Sekcja **Wygląd** (`SimParams`)
| Pole w `SimParams` | Widget ImGui | Sugerowany zakres / typ | Uwagi |
| :--- | :--- | :--- | :--- |
| `boidSize` | `ImGui::SliderFloat` | `1.0f` – `20.0f` | Skala trójkąta w `boid.vert` |
| `boidColor` | `ImGui::ColorEdit3` | `glm::value_ptr(params.boidColor)` | `glm::vec3` ma ciągły układ 3×`float`, więc wskaźnik pasuje bezpośrednio do `float[3]` |

### Ważne niezmienniki wartości (walidacja po suwakach!)
Zaraz po wywołaniu suwaków wymuś w kodzie dwa proste zabezpieczenia, aby użytkownik nie wprowadził shaderów w sprzeczny stan:
1. Jeśli `params.protectedRange > params.visualRange`: dopasuj drugą wartość (np. podnieś `visualRange`, gdy użytkownik ciągnął `protectedRange`, albo obniż `protectedRange`, gdy zmniejszał `visualRange`).
2. Jeśli `params.minSpeed > params.maxSpeed`: analogicznie wyrównaj obie granice — bez tego warunek w `boid.comp` (`if (speed > maxSpeed)` / `else if (speed < minSpeed)`) zacznie wymuszać nienaturalne skoki prędkości.

---

## Krok 7 (Bonus): Zmiana liczby boidów (`NUM_BOID`) z poziomu GUI

Obecnie `NUM_BOID` w `src/main.cpp` ma wartość `100000`. Przy algorytmie $O(N^2)$ (przed optymalizacją Uniform Grid z Etapu 7) 100 000 boidów wykonuje $10^{10}$ par sprawdzeń na klatkę, co może mocno obniżyć responsywność suwaków ImGui.

Jeśli chcesz móc wygodnie zmieniać liczbę boidów w trakcie działania programu (np. `1 000`, `5 000`, `15 000`):
1. Dodaj w UI pole `ImGui::SliderInt` (lub `ImGui::InputInt`) modyfikujące **tymczasową zmienną** `pendingNumBoids` (np. zakres `100` – `30000`) oraz przycisk **`Zastosuj liczbę boidów`** (ustawiający flagę `resizeRequested = true` w `AppState`).
   - **Dlaczego przycisk, a nie zmiana na żywo w każdej klatce przeciągania suwaka?** Ponieważ zmiana rozmiaru stada wymaga realokacji obu buforów SSBO w VRAM (`glBufferData`) oraz wygenerowania całego wektora na CPU.
2. Gdy `resizeRequested` jest `true` (w pętli głównej, zamiast albo razem z logiką resetu):
   - zaktualizuj `NUM_BOID = pendingNumBoids`,
   - wygeneruj na nowo wektor `boids` dla nowego rozmiaru i aktualnych `fbWidth`, `fbHeight`,
   - przelicz `bufferSize = sizeof(Boid) * boids.size()`,
   - **realokuj oba bufory SSBO** za pomocą `glBufferData` (nie `glBufferSubData`, bo zmienił się rozmiar!): `ssbo[readIdx]` z `boids.data()`, a `ssbo[writeIdx]` z `nullptr`,
   - ustaw `appState.titleDirty = true` oraz `resizeRequested = false`.

---

## Krok 8: Checklista testów po implementacji

Po zbudowaniu i uruchomieniu projektu zweryfikuj każdy z poniższych punktów:

- [ ] **Konfiguracja CMake i build:** `FetchContent` pobiera `imgui`, kompilacja i linkowanie przechodzą bez błędów i ostrzeżeń o brakujących symbolach.
- [ ] **Renderowanie na wierzchu:** panel Dear ImGui pojawia się nad lecącymi boidami i jest czytelny (nie przykrywa go stado ani czyszczenie tła).
- [ ] **Strojenie na żywo:** przesunięcie `boidSize`, `boidColor`, `separationWeight`, `alignmentWeight`, `cohesionWeight` oraz `visualRange` natychmiast zmienia zachowanie lub wygląd boidów.
- [ ] **Walidacja niezmienników:** nie da się ustawić `protectedRange > visualRange` ani `minSpeed > maxSpeed`.
- [ ] **Przyciski vs skróty klawiszowe:** przycisk `Pauza`/`Wznów` oraz klawisz `Spacja` działają spójnie i natychmiast aktualizują zarówno panel, jak i tytuł okna; przycisk `Reset stada` i klawisz `R` losują boidy od nowa (również w trakcie pauzy).
- [ ] **Przechwytywanie klawiatury (`WantCaptureKeyboard`):** `Ctrl+Click` na dowolnym suwaku i wpisanie liczby z klawiatury działa poprawnie, a naciśnięcie `Spacji` lub `R` podczas edycji pola nie przełącza pauzy ani nie resetuje stada.
- [ ] **Minimalizacja okna:** zminimalizowanie i przywrócenie okna nie powoduje błędu asercji ImGui ani crasha OpenGL.
- [ ] **Czyste zamykanie i brak błędów GL:** zamknięcie okna (`X` lub `ESC`) przebiega czysto (kod wyjścia `0`), a `glDebugCallback` nie wypisuje żadnych błędów OpenGL ani w trakcie pracy, ani przy zamykaniu.
