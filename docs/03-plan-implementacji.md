# 03 — Plan implementacji projektu BoidsGPU

Plan zakłada **przyrostowe budowanie projektu** — po każdym etapie aplikacja kompiluje się, uruchamia i daje widoczny efekt, co drastycznie ułatwia wykrywanie błędów (szczególnie w OpenGL, gdzie błąd często objawia się po prostu czarnym ekranem).

---

## Etap 0: Porządki w buildzie (CMake + GLAD)
**Cel:** Doprowadzenie do sytuacji, w której pusty `src/main.cpp` kompiluje się i linkuje z GLFW, GLM, GLAD i OpenGL.

- [ ] Zmiana nazwy pliku `CMakeList.txt` na **`CMakeLists.txt`**.
- [ ] Poprawienie ścieżek GLAD w `CMakeLists.txt` tak, by zgadzały się z katalogiem `external/` (`external/src/glad.c` oraz `external/include`) — lub przeniesienie plików do `external/glad/`.
- [ ] Dodanie kopiowania (lub ścieżki) do folderu `shaders/`, aby aplikacja łatwo odnajdywała pliki `.vert`, `.frag`, `.comp` niezależnie od katalogu uruchomienia.
- [ ] Pierwsza konfiguracja i kompilacja CMake (weryfikacja, że `FetchContent` pobiera GLFW 3.4 i GLM 1.0.1 bez błędów).

---

## Etap 1: "Hello Window" — GLFW + GLAD + OpenGL 4.3
**Cel:** Otwarcie okna aplikacji z aktywnym kontekstem OpenGL 4.3 i czystym tłem.

- [ ] Inicjalizacja GLFW z ustawieniem OpenGL 4.3 (`MAJOR = 4`, `MINOR = 3`).
- [ ] Utworzenie okna (`glfwCreateWindow`) i kontekstu (`glfwMakeContextCurrent`).
- [ ] Załadowanie funkcji OpenGL przez `gladLoadGLLoader`.
- [ ] Wypisanie w konsoli wersji OpenGL i nazwy GPU (`glGetString(GL_VERSION)`, `glGetString(GL_RENDERER)`) jako potwierdzenie poprawnej inicjalizacji.
- [ ] Dodanie callbacku zmiany rozmiaru okna (`glViewport`) oraz zamykania klawiszem `ESC`.
- [ ] Opcjonalnie: włączenie **OpenGL Debug Output** (`glDebugMessageCallback` — dostępne w standardzie od OpenGL 4.3!), co od razu pokazuje dokładne komunikaty błędów GPU w konsoli.
- [ ] Pętla główna czyszcząca ekran (`glClearColor` + `glClear`) i zamieniająca bufory (`glfwSwapBuffers`).

---

## Etap 2: Infrastruktura shaderów i pierwszy statyczny boid
**Cel:** Zobaczenie pierwszego trójkąta (kształtu boida) na ekranie i potwierdzenie działania pipeline'u graficznego.

- [ ] Napisanie prostego modułu `Shader` (np. `src/shader.hpp` / `src/shader.cpp`) potrafiącego:
  - wczytać kod GLSL z dysku,
  - skompilować program graficzny (`Vertex + Fragment`),
  - skompilować program obliczeniowy (`Compute`),
  - wypisywać dokładne logi błędów kompilacji i linkowania.
- [ ] Utworzenie podstawowych shaderów w `shaders/`:
  - `shaders/boid.vert`
  - `shaders/boid.frag`
- [ ] Zdefiniowanie geometrii pojedynczego boida (mała strzałka/trójkąt w VAO/VBO) i wyświetlenie go na środku ekranu z macierzą projekcji ortogonalnej (`glm::ortho`).

---

## Etap 3: Instanced Rendering + SSBO (tysiące nieruchomych boidów)
**Cel:** Wyświetlenie np. 5 000 losowo rozmieszczonych boidów obróconych w losowych kierunkach jednym wywołaniem `glDrawArraysInstanced`.

- [ ] Zdefiniowanie struktury `Boid` (`glm::vec2 position`, `glm::vec2 velocity`) zgodnej z `std430`.
- [ ] Wygenerowanie na CPU wektora $N$ boidów z losowymi pozycjami w przestrzeni świata i losowymi znormalizowanymi prędkościami.
- [ ] Utworzenie dwóch buforów SSBO (`ssbo[0]` i `ssbo[1]`) i wysłanie danych początkowych na GPU (`glBufferData`).
- [ ] Aktualizacja `shaders/boid.vert`, aby czytał `position` i `velocity` z SSBO po `gl_InstanceID`, obracał trójkąt w kierunku wektora `velocity` i przesuwał go na ekranie.
- [ ] Zmiana rysowania na `glDrawArraysInstanced(GL_TRIANGLES, 0, vertexCount, numBoids)`.

---

## Etap 4: Compute Shader — ruch i granice świata (Ping-Pong SSBO)
**Cel:** Boidy płynnie latają po ekranie w 60+ FPS, sterowane wyłącznie przez GPU.

- [ ] Utworzenie `shaders/boids.comp` (`#version 430 core`, `layout(local_size_x = 256) in;`).
- [ ] Zaimplementowanie w Compute Shaderze prostego całkowania ruchu:
  ```glsl
  pos += vel * dt;
  ```
- [ ] Obsługa granic świata (np. miękkie odbicie/zawracanie przy marginesie ekranu lub zawijanie *wrap-around*).
- [ ] Dodanie do pętli głównej:
  1. podpięcia `ssbo[readIdx]` (binding 0) i `ssbo[writeIdx]` (binding 1),
  2. `glDispatchCompute((numBoids + 255) / 256, 1, 1)`,
  3. `glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT)`,
  4. renderowania z `ssbo[writeIdx]`,
  5. zamiany `readIdx` z `writeIdx`.

---

## Etap 5: Właściwy algorytm Boids (3 reguły Reynoldsa)
**Cel:** Pojawienie się realistycznego zachowania stadnego (grupowanie, fale, unikanie zderzeń).

- [ ] Rozbudowa `shaders/boids.comp` o pętlę po sąsiadach w promieniu widzenia:
  - **Separacja** (odpychanie od boidów bliższych niż `protectedRange`),
  - **Wyrównanie** (średnia prędkość sąsiadów w `visualRange`),
  - **Spójność** (kierunek do środka masy sąsiadów w `visualRange`).
- [ ] Opcjonalnie: ograniczenie pola widzenia (*Field of View* — boid ignoruje sąsiadów dokładnie za swoim ogonem, co poprawia naturalność).
- [ ] Zastosowanie wag sił (`separationWeight`, `alignmentWeight`, `cohesionWeight`) przekazywanych jako uniformy.
- [ ] Ograniczenie prędkości (`minSpeed`, `maxSpeed`) i maksymalnego przyspieszenia/skrętu (`maxForce`).
- [ ] Przetestowanie różnych liczb boidów (np. 1 000, 5 000, 15 000) i pomiar czasu klatki (FPS w tytule okna).

---

## Etap 6: Wizualia i interaktywność
**Cel:** Zamiana działającego prototypu w efektowną, interaktywną symulację.

- [ ] Kolorowanie boidów we Fragment/Vertex Shaderze (np. kolor zależny od kąta lotu lub prędkości, albo delikatny efekt glow / antyaliasing MSAA).
- [ ] Interakcja z myszą (LPM: przyciąganie boidów, PPM: drapieżnik odstraszający stado).
- [ ] Pauza (`Spacja`), reset symulacji (`R`).
- [ ] *(Opcjonalnie)* Integracja **Dear ImGui** do strojenia wszystkich parametrów symulacji suwakami na żywo.

---

## Etap 7 (Opcjonalny — zaawansowany): Przyspieszenie do 100 000+ boidów lub przejście w 3D
Jeśli zechcesz wycisnąć maksimum z GPU lub rozwinąć projekt dalej:

- **Optymalizacja $O(N^2) \rightarrow O(N \cdot k)$:** Podział świata na jednorodną siatkę (*Uniform Grid / Spatial Hashing*) na GPU, dzięki czemu każdy boid sprawdza wyłącznie sąsiadów ze swojej komórki i 8 komórek sąsiednich (w 2D) zamiast całego stada.
- **Rozszerzenie do 3D:** Zamiana `vec2` na `vec4` w SSBO, kamera orbitalna (`glm::perspective` + `glm::lookAt`), prosta bryła boida 3D (np. ostrosłup z prostym cieniowaniem kierunkowym) i akwarium/sześcian ograniczający.
