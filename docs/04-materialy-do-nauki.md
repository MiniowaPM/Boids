# 04 — Materiały do nauki: OpenGL, CMake i Boids

Ten dokument to zebrana ścieżka nauki ze sprawdzonymi źródłami (strony, dokumentacja i filmy na YouTube), ułożona dokładnie pod potrzeby projektu **BoidsGPU** (C++17, CMake, OpenGL 4.3, Compute Shaders, SSBO, Instancing).

---

## Zalecana kolejność nauki (żeby nie utonąć w materiałach)

1. **CMake (1–2 wieczory)** — zrozumienie targetów (`add_executable`, `add_library`, `target_link_libraries`) i `FetchContent`, żeby świadomie naprawić i rozbudować swój plik `CMakeLists.txt`.
2. **Podstawy OpenGL (Etapy 1–2)** — okno GLFW + GLAD, VAO/VBO, Vertex + Fragment Shader, jeden trójkąt na ekranie.
3. **Instancing + SSBO + Compute Shaders (Etapy 3–4)** — rysowanie tysięcy obiektów jednym wywołaniem i przesuwanie ich na GPU.
4. **Algorytm Boids (Etap 5+)** — 3 reguły Reynoldsa, siły sterujące, granice świata i ewentualna optymalizacja siatką przestrzenną (*Uniform Grid*).

---

## 1. OpenGL 4.3 (od zera do Compute Shaderów)

### Najlepsze strony i dokumentacja
- **LearnOpenGL — podstawy (absolutny numer 1 do nauki nowoczesnego OpenGL):**
  - [Hello Window (GLFW + GLAD + pętla główna)](https://learnopengl.com/Getting-started/Hello-Window) — idealne pod Etap 1.
  - [Hello Triangle (VAO, VBO, podstawowy pipeline, pierwszy trójkąt)](https://learnopengl.com/Getting-started/Hello-Triangle) — obowiązkowa lektura pod Etap 2.
  - [Shaders (GLSL, uniformy, klasa Shader)](https://learnopengl.com/Getting-started/Shaders) — jak ładować, kompilować i przekazywać zmienne do shaderów.
- **LearnOpenGL — techniki kluczowe dla `BoidsGPU`:**
  - [Instancing (`glDrawArraysInstanced`, `gl_InstanceID`)](https://learnopengl.com/Advanced-OpenGL/Instancing) — dokładnie mechanizm, którym będziemy rysować tysiące boidów.
  - [Compute Shaders — Introduction (OpenGL 4.3)](https://learnopengl.com/Guest-Articles/2022/Compute-Shaders/Introduction) — świetne wprowadzenie do `glDispatchCompute`, `local_size`, grup roboczych i `glMemoryBarrier`.
- **Dokumentacja techniczna (do sprawdzania konkretnych funkcji):**
  - [docs.gl (Referencja API OpenGL 4)](https://docs.gl/) — najczytelniejsza ściągawka z parametrami każdej funkcji `gl*` (wybierz filtr **gl4** w lewym górnym rogu).
  - [Khronos OpenGL Wiki — Compute Shader](https://www.khronos.org/opengl/wiki/Compute_Shader) — dokładny opis zmiennych wbudowanych (`gl_GlobalInvocationID`, `gl_WorkGroupID`, limity sprzętowe).
  - [Khronos OpenGL Wiki — Shader Storage Buffer Object (SSBO)](https://www.khronos.org/opengl/wiki/Shader_Storage_Buffer_Object) — opis `layout(std430)` i zasad wyrównania pamięci.

### Najlepsze filmy i playlisty na YouTube
- **The Cherno — OpenGL Series (Playlista):**
  - [OpenGL Playlist — The Cherno](https://www.youtube.com/playlist?list=PLlrATfBNZ98foTJPJ_Ev03c2oq3-PYOS2)
  - *Dlaczego warto:* fenomenalnie tłumaczy **dlaczego** OpenGL działa jako maszyna stanów, czym są Vertex Buffers, Vertex Arrays i błędy OpenGL. Warto obejrzeć pierwszych ~12–15 odcinków (uwaga: używa GLEW zamiast GLAD, ale idea loadera jest identyczna).
- **Victor Gordan — Modern OpenGL + Compute Shaders:**
  - [OpenGL Tutorials Playlist — Victor Gordan](https://www.youtube.com/playlist?list=PLPaoO-vpZnumdcb4tZc4x5Q-v7CkrQ6M-) — używa dokładnie **GLFW + GLAD + GLM**, czyli takiego samego stosu jak u nas.
  - [Modern OpenGL Tutorial — Compute Shaders (YouTube)](https://www.youtube.com/watch?v=qPM3Fm0gqGo) — konkretny odcinek o Compute Shaderach w OpenGL 4.3.

---

## 2. CMake (Modern CMake + `FetchContent`)

### Najlepsze strony i dokumentacja
- [An Introduction to Modern CMake](https://cliutils.gitlab.io/modern-cmake/) — zwięzła, darmowa książka online. Uczy **nowoczesnego CMake** opartego na targetach (zamiast przestarzałych globalnych komend z Internetu sprzed 15 lat). Przeczytaj rozdziały *Introduction*, *Basics* i *Adding Features*.
- [Oficjalny tutorial CMake (cmake.org)](https://cmake.org/cmake/help/latest/guide/tutorial/index.html) — oficjalny przewodnik krok po kroku od prostego `CMakeLists.txt` po targety i biblioteki.
- [Dokumentacja modułu `FetchContent`](https://cmake.org/cmake/help/latest/module/FetchContent.html) — dokładnie ten moduł pobiera u Ciebie GLFW i GLM z GitHuba.

### Film na YouTube
- [Deniz Bahadir — "More Modern CMake" (Meeting C++)](https://www.youtube.com/watch?v=y7ndUhdQuU8) — jeden z najlepszych wykładów tłumaczących filozofię targetów (`PRIVATE`, `PUBLIC`, `INTERFACE`) w CMake.

### Szybkie zrozumienie tego, co JUŻ masz w swoim pliku CMake
W Twoim pliku konfiguracyjnym używasz czterech kluczowych pojęć Modern CMake:
1. **Target (`add_executable` / `add_library`)** — obiekt budowania (Twój program `boids` albo statyczna biblioteka `glad`). W nowoczesnym CMake wszystkie ustawienia przypinasz do konkretnego targetu, nie globalnie.
2. **`FetchContent_Declare` + `FetchContent_MakeAvailable`** — w trakcie kroku konfiguracji (`cmake -S . -B build`) pobiera kod źródłowy zależności (tu: `glfw` 3.4 i `glm` 1.0.1) do folderu build i udostępnia ich targety (`glfw`, `glm::glm`).
3. **`target_include_directories(target PUBLIC/PRIVATE ścieżka)`** — mówi kompilatorowi, gdzie szukać nagłówków `#include <...>`.
   - `PUBLIC` dla `glad` oznacza: *"zarówno sama biblioteka `glad`, jak i każdy target, który z nią linkuje (czyli `boids`), ma widzieć ten katalog z nagłówkami"*.
4. **`target_link_libraries(boids PRIVATE ...)`** — podpina biblioteki do pliku wykonywalnego `boids` i automatycznie dziedziczy ich ścieżki `PUBLIC` do nagłówków.

---

## 3. Algorytm Boids i symulacja na GPU

### Najlepsze strony i artykuły
- [Craig Reynolds — oryginalna strona Boids (red3d.com)](https://www.red3d.com/cwr/boids/) — źródło u samego twórcy algorytmu (1986). Opisuje ideę trzech reguł (*Separation*, *Alignment*, *Cohesion*) oraz zachowań sterujących (*Steering Behaviors*).
- [Conrad Parker — Boids Pseudocode (kfish.org)](http://www.kfish.org/boids/pseudocode.html) — klasyczny, bardzo czytelny zapis krok po kroku wszystkich reguł (świetny punkt wyjścia do samodzielnego przeliczenia wzorów na wektory w GLSL).
- [Ben Eater — Interaktywne demo Boids (eater.net/boids)](https://eater.net/boids) — prosta, interaktywna symulacja w przeglądarce z suwakami. Genialna do wyczucia intuicji, jak zmiana wag wpływa na zachowanie stada.
- [Hunter Adams — Boids Algorithm (vanhunteradams.com)](https://vanhunteradams.com/Boids/Boids-algorithm.html) — bardzo przejrzyste rozbicie matematyki na dwa promienie (`protectedRange` dla separacji oraz `visualRange` dla wyrównania i spójności) wraz z miękkimi granicami ekranu i limitami prędkości.

### Najlepszy film na YouTube
- [Sebastian Lague — "Coding Adventure: Boids" (YouTube)](https://www.youtube.com/watch?v=bqtqltqcQhw) — absolutny klasyk: świetnie wizualizuje działanie wszystkich trzech reguł, pole widzenia, unikanie przeszkód oraz **przeniesienie obliczeń do Compute Shadera na GPU** (w Unity/HLSL, ale sama koncepcja buforów i równoległego liczenia 1:1 odpowiada naszemu OpenGL Compute Shaderowi).

---

## 4. Jak czytać wzory Boids przed implementacją (skrót matematyczny)

Dla każdego boida $i$ z pozycją $\vec{p}_i$ i prędkością $\vec{v}_i$ przeglądamy każdego innego boida $j \neq i$ w odległości $d = \|\vec{p}_j - \vec{p}_i\|$:

1. **Separacja** (dla $d < R_{\text{sep}}$):
   sumujemy wektory odpychające od zbyt bliskich sąsiadów, np. $\sum (\vec{p}_i - \vec{p}_j)$ (często ważone przez $1/d$ lub $1/d^2$, by im bliższy sąsiad, tym silniejsze odbicie).
2. **Wyrównanie** (dla $d < R_{\text{vis}}$):
   liczymy średnią prędkość sąsiadów $\bar{v} = \frac{1}{k}\sum \vec{v}_j$ i kierujemy się w jej stronę: $\vec{F}_{\text{align}} = \bar{v} - \vec{v}_i$.
3. **Spójność** (dla $d < R_{\text{vis}}$):
   liczymy środek masy sąsiadów $\bar{p} = \frac{1}{k}\sum \vec{p}_j$ i kierujemy się ku niemu: $\vec{F}_{\text{coh}} = \bar{p} - \vec{p}_i$.
4. **Aktualizacja ruchu (całkowanie Eulera):**
   - dodajemy ważoną sumę sił (z opcjonalnym przycięciem długości do `maxForce`) do $\vec{v}_i$,
   - dodajemy miękką siłę zawracającą przy krawędziach świata,
   - pilnujemy, by prędkość $\|\vec{v}_i\|$ mieściła się w przedziale $[v_{\min}, v_{\max}]$,
   - aktualizujemy pozycję: $\vec{p}_{i,\text{new}} = \vec{p}_i + \vec{v}_{i,\text{new}} \cdot \Delta t$.

> **Wskazówka wydajnościowa (zagwozdka GPU):** Przy sprawdzaniu dystansu w pętli często porównuje się **kwadrat odległości** (`dot(diff, diff) < radius * radius`) zamiast `length(diff) < radius`, aby uniknąć kosztownego pierwiastka `sqrt` dla każdego boida poza zasięgiem!
