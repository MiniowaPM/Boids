# 02 — Architektura, renderowanie i pipeline GPU

## 1. Jak ma działać projekt `BoidsGPU`?

Projekt implementuje klasyczną symulację zachowania stadnego (**Boids** — algorytm Craiga Reynoldsa z 1986 r.), w której każdy pojedynczy osobnik (*boid*) porusza się autonomicznie wyłącznie na podstawie lokalnych informacji o swoich najbliższych sąsiadach. Z prostych reguł lokalnych wyłania się złożony, organiczny ruch całego stada (tzw. *emergencja*).

### Trzy główne reguły ruchu boida
W każdej klatce każdy boid przegląda sąsiadów w swoim promieniu widzenia (`perceptionRadius`) i wylicza siły sterujące:

1. **Separacja (*Separation*)** — odsuwaj się od sąsiadów, którzy są zbyt blisko, aby uniknąć kolizji.
2. **Wyrównanie (*Alignment*)** — dopasuj swój kierunek i prędkość do średniego wektora prędkości sąsiadów.
3. **Spójność (*Cohesion*)** — kieruj się w stronę średniej pozycji (środka masy) lokalnej grupy sąsiadów.

Dodatkowo stosuje się:
- **granice świata** (zawijanie ekranu *wrap-around* jak w grze Asteroids, albo miękka siła zawracająca od krawędzi — miękkie ściany wyglądają znacznie naturalniej),
- **limity prędkości** (`minSpeed`, `maxSpeed`) oraz maksymalnej siły skrętu (`maxForce`), żeby ruch był płynny i realistyczny,
- *(opcjonalnie)* interakcję z kursorem myszy (przyciąganie boidów do kursora lub ucieczka przed "drapieżnikiem").

### Dlaczego na GPU zamiast na CPU?
W naiwnej wersji algorytmu każdy z $N$ boidów sprawdza pozostałe $N - 1$ boidów, co daje złożoność $O(N^2)$:
- dla $N = 1\,000$ to $1\,000\,000$ porównań na klatkę,
- dla $N = 10\,000$ to $100\,000\,000$ porównań na klatkę.

CPU ma kilka–kilkanaście rdzeni, więc przy kilku tysiącach boidów szybko spada liczba klatek na sekundę. **GPU ma tysiące równoległych wątków** — dzięki **Compute Shaderom w OpenGL 4.3** każdy wątek GPU oblicza równocześnie ruch jednego boida, a obliczone pozycje **nie muszą nigdy wracać do pamięci RAM (CPU)** — od razu są rysowane na ekranie.

---

## 2. W czym i jak będzie to renderowane? (Stos technologiczny)

Projekt nie używa gotowego silnika gier (jak Unity/Unreal), lecz buduje własny, lekki i bardzo szybki renderer natywny w C++17:

| Warstwa | Technologia | Rola w projekcie |
| :--- | :--- | :--- |
| **Okno i wejście** | **GLFW 3.4** | Tworzy natywne okno systemu operacyjnego (Windows), zakłada kontekst **OpenGL 4.3**, obsługuje klawiaturę, mysz, zmianę rozmiaru okna i podwójne buforowanie (*double buffering*). |
| **Loader API** | **GLAD (OpenGL 4.3)** | Ładuje ze sterownika karty graficznej wskaźniki do funkcji nowoczesnego OpenGL 4.3 (w tym Compute Shaders i SSBO). |
| **Obliczenia i grafika** | **OpenGL 4.3 + GLSL (`#version 430 core`)** | Wykonuje symulację fizyki stada w **Compute Shaderze** oraz renderuje boidy na ekran za pomocą **Vertex** i **Fragment Shadera**. |
| **Matematyka (CPU)** | **GLM 1.0.1** | Zapewnia wektory (`glm::vec2`, `glm::vec4`) i macierze (`glm::mat4`, np. `glm::ortho` dla kamery 2D lub `glm::perspective` dla 3D) kompatybilne pamięciowo z typami GLSL. |
| **UI debugowe *(opcjonalnie)*** | **Dear ImGui** *(późniejszy etap)* | Pozwala dodać suwaki na ekranie do zmiany wag Separacji/Wyrównania/Spójności, promienia widzenia i prędkości w czasie rzeczywistym bez rekompilacji. |

### Jak fizycznie rysujemy tysiące boidów? (**Instanced Rendering + Zero-Copy SSBO**)
Zamiast wywoływać `glDrawArrays` osobno dla każdego boida (10 000 wywołań rysowania zabiłoby wydajność narzutem sterownika), używamy **Instancingu**:

1. W buforze geometrii (**VBO**) trzymamy **tylko jeden** bazowy kształt boida — np. w 2D jest to mały trójkąt / grot strzałki skierowany wzdłuż osi $+X$ lub $+Y$ (zaledwie 3–4 wierzchołki!).
2. Dane wszystkich $N$ boidów (pozycja + prędkość) leżą w pamięci VRAM w buforze **SSBO** (*Shader Storage Buffer Object*).
3. Wywołujemy **jedno polecenie rysowania**:
   ```cpp
   glDrawArraysInstanced(GL_TRIANGLES, 0, 3, NUM_BOIDS);
   ```
4. Karta graficzna uruchamia **Vertex Shader** dla każdego wierzchołka każdej instancji. Shader odczytuje wbudowaną zmienną `gl_InstanceID` (numer boida od `0` do `N-1`), pobiera jego `position` i `velocity` bezpośrednio z SSBO:
   - wylicza kąt obrotu z wektora prędkości (`atan(vel.y, vel.x)` lub buduje macierz obrotu z znormalizowanego `vel`),
   - obraca bazowy trójkąt w kierunku lotu,
   - przesuwa go na pozycję `position`,
   - rzutuje macierzą projekcji do współrzędnych ekranu (NDC).
5. **Fragment Shader** koloruje piksele boida (np. na podstawie kierunku lotu, prędkości lub delikatnego gradientu od dziobu do ogona).

---

## 3. Pipeline projektu (przepływ danych i klatki)

Cały cykl życia aplikacji dzieli się na **Inicjalizację** (raz przy starcie) oraz **Pętlę główną** (wykonywaną 60+ razy na sekundę).

```mermaid
flowchart TD
    subgraph INIT["Inicjalizacja (CPU -> GPU, raz na starcie)"]
        A["GLFW: okno + kontekst OpenGL 4.3"] --> B["GLAD: załadowanie funkcji OpenGL 4.3"]
        B --> C["Kompilacja shaderów GLSL\n(boids.comp, boid.vert, boid.frag)"]
        C --> D["Alokacja 2 buforów SSBO (Ping-Pong: A i B)\n+ losowe pozycje/prędkości początkowe"]
        D --> E["Konfiguracja VAO/VBO\n(geometria 1 trójkąta/strzałki)"]
    end

    subgraph LOOP["Pętla główna (każda klatka)"]
        F["CPU: Oblicz deltaTime + odczytaj wejście (GLFW)"] --> G["Etap 1: COMPUTE PASS (boids.comp)\nSSBO_in (read) -> obliczenie sił -> SSBO_out (write)\nglDispatchCompute(ceil(N / 256), 1, 1)"]
        G --> H["Synchronizacja GPU:\nglMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT)"]
        H --> I["Etap 2: RENDER PASS (boid.vert + boid.frag)\nglClear + glDrawArraysInstanced(GL_TRIANGLES, 0, 3, N)\nVertex Shader czyta SSBO_out po gl_InstanceID"]
        I --> J["Etap 3: PREZENTACJA\nglfwSwapBuffers() + glfwPollEvents()\nZamiana ról buforów: swap(SSBO_in, SSBO_out)"]
        J --> F
    end

    E --> F
```

---

## 4. Najważniejsze zagwozdki techniczne (pułapki OpenGL 4.3)

Te 4 punkty to klasyczne źródła błędów przy Compute Shaderach — warto mieć je zawsze z tyłu głowy:

### 1. Dlaczego DWA bufory SSBO (**Ping-Pong / Double Buffering danych**)?
Gdyby wszystkie wątki GPU czytały i nadpisywały **ten sam** bufor SSBO jednocześnie, pojawiłby się klasyczny **wyścig danych (*data race*)**: boid nr 500 mógłby obliczać swoją pozycję na podstawie *starej* pozycji boida nr 800 i *nowej* pozycji boida nr 10.
Rozwiązanie to **dwa identyczne bufory (`SSBO A` i `SSBO B`)**:
- w klatkach parzystych: Compute Shader **czyta** z `A` (`readonly`) i **zapisuje** nowy stan do `B` (`writeonly`); Render Pass rysuje z `B`;
- w klatkach nieparzystych: role się odwracają — Compute Shader czyta z `B`, zapisuje do `A`, a Render Pass rysuje z `A`.

### 2. Bariera pamięci (`glMemoryBarrier`)
Polecenia w OpenGL są wykonywane **asynchronicznie** na GPU. Po wywołaniu `glDispatchCompute(...)` sterownik może zacząć uruchamiać `glDrawArraysInstanced(...)` zanim Compute Shader skończy zapisywać do SSBO!
Dlatego **zawsze** między Compute Passem a Render Passem musi stać:
```cpp
glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
```
To mówi karcie graficznej: *"Zanim jakikolwiek kolejny shader odczyta dane z SSBO, upewnij się, że wszystkie zapisy z Compute Shadera są zakończone i widoczne w pamięci"*.

### 3. Wyrównanie pamięci w SSBO (`layout(std430)`)
Struktura w C++ i struktura w GLSL muszą mieć **identyczny układ bajtów w pamięci**.
Dla symulacji 2D najczystsza i najbezpieczniejsza struktura to dwa `vec2` (łącznie 16 bajtów — idealnie wyrównane do 16B!):

```cpp
// C++ (z GLM)
struct Boid {
    glm::vec2 position; // 8 bajtów (offset 0)
    glm::vec2 velocity; // 8 bajtów (offset 8)
}; // Razem: 16 bajtów — brak ukrytego paddingu!
```

```glsl
// GLSL (Compute Shader & Vertex Shader)
struct Boid {
    vec2 position;
    vec2 velocity;
};

layout(std430, binding = 0) readonly buffer BoidsIn {
    Boid boidsIn[];
};
```

> **Uwaga na 3D:** Jeśli kiedyś rozszerzysz projekt do 3D, **nie używaj `vec3`** w strukturze SSBO (bo `vec3` w `std430` ma wyrównanie 16 bajtów, co często powoduje rozjazd z `glm::vec3` o rozmiarze 12 bajtów!). W 3D używa się zawsze `vec4 position` i `vec4 velocity` (z niewykorzystanym komponentem `.w`, albo np. `.w` jako dodatkowy parametr).

### 4. Rozmiar grupy roboczej (`local_size_x`) i zabezpieczenie przed wyjściem poza tablicę
W Compute Shaderze definiujemy rozmiar grupy roboczej, np.:
```glsl
layout(local_size_x = 256) in;
```
Jeśli mamy np. $N = 1000$ boidów, musimy uruchomić `ceil(1000 / 256) = 4` grupy robocze (`4 * 256 = 1024` wątków). Ostatnie 24 wątki wyjdą poza rozmiar tablicy!
Dlatego pierwszą linijką w `main()` Compute Shadera **zawsze** musi być strażnik:
```glsl
uint idx = gl_GlobalInvocationID.x;
if (idx >= numBoids) return;
```
