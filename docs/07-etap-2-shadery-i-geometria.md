# 07 — Etap 2: `boid.vert`, `boid.frag` i geometria pojedynczego boida

**Cel Etapu 2:** Uruchomić kompletny graficzny pipeline OpenGL 4.3 — wczytać własne shadery z folderu `shaders/`, zdefiniować kształt jednego boida w VAO/VBO i wyświetlić go na ekranie (najpierw w prostym układzie NDC, a następnie z macierzą projekcji ortogonalnej `glm::ortho`).

---

## 1. Zanim zaczniesz: skąd aplikacja znajdzie folder `shaders/`?

Gdy uruchamiasz `boids.exe`, jego katalogiem roboczym (*Working Directory*) jest zazwyczaj folder builda (np. `build/Debug/` lub `out/build/...`), a nie katalog główny repozytorium. Dlatego ścieżka względna `"shaders/boid.vert"` może zakończyć się błędem *Failed to open shader file*.

Masz dwa czyste rozwiązania w `CMakeLists.txt`:
- **Opcja A (najwygodniejsza podczas nauki):** Zdefiniuj makro preprocesora przez `target_compile_definitions` dla targetu `boids` wskazujące na katalog `${CMAKE_SOURCE_DIR}/shaders`. Dzięki temu `boids.exe` zawsze czyta bezpośrednio pliki z Twojego folderu `shaders/` — gdy poprawisz literówkę w shaderze, wystarczy samo ponowne uruchomienie bez kopiowania plików.
- **Opcja B:** Dodaj krok po budowaniu (`add_custom_command` z `POST_BUILD`), który kopiuje folder `shaders/` obok wygenerowanego `boids.exe`.

---

## 2. Co zawiera i za co odpowiada `shaders/boid.vert` (Vertex Shader)?

**Rola:** Vertex Shader uruchamia się na GPU **raz dla każdego wierzchołka** rysowanego kształtu (dla jednego trójkąta: 3 razy; później przy 10 000 instancji: 30 000 razy równolegle). Jego jedynym obowiązkowym zadaniem jest wyznaczenie ostatecznej pozycji wierzchołka w przestrzeni znormalizowanej ekranu (**NDC**, od `-1.0` do `+1.0` w osiach X i Y) i zapisanie jej do wbudowanej zmiennej wyjściowej `gl_Position` typu `vec4`.

### Z czego składa się `boid.vert` w Etapie 2:
1. **Deklaracja wersji GLSL** w pierwszej linii pliku: `#version 430 core` (musi być absolutnie pierwszą linią, bez spacji/komentarzy przed nią, odpowiada OpenGL 4.3 Core).
2. **Wejście z VBO (atrybut wierzchołka):** deklaracja zmiennej wejściowej `vec2` przypisanej do slotu `0` (`layout(location = 0) in vec2 ...`). Ten numer `0` musi zgadzać się z pierwszym argumentem funkcji `glVertexAttribPointer` po stronie C++.
3. **Uniformy (w kroku 2B):**
   - macierz projekcji ortogonalnej `mat4` (przesyłana z CPU za pomocą `glm::ortho`),
   - opcjonalnie testowy środek i skala boida (np. `vec2` pozycji + `float` rozmiaru), aby umieścić statycznego boida na środku okna o właściwej wielkości w pikselach.
4. **Funkcja `main()`:** bierze lokalną pozycję wierzchołka `vec2`, przekształca ją do przestrzeni ekranu (w kroku 2A wprost jako `vec4(aPos, 0.0, 1.0)`, w kroku 2B przez przemnożenie z macierzą projekcji i przesunięciem/skalą) i przypisuje wynik do `gl_Position`.

> **Dlaczego `vec4` ma na końcu `0.0` i `1.0`?**
> - `0.0` to współrzędna głębi `Z` (w 2D wszystko leży na jednej płaszczyźnie `z = 0`).
> - `1.0` to współrzędna jednorodna `W` (oznaczająca punkt, a nie kierunek — niezbędna, aby macierze `4×4` potrafiły wykonywać przesunięcie / translację!).

---

## 3. Co zawiera i za co odpowiada `shaders/boid.frag` (Fragment Shader)?

**Rola:** Po zakończeniu Vertex Shadera karta graficzna składa 3 wierzchołki w trójkąt i uruchamia etap **rasteryzacji** — wyznacza wszystkie piksele (fragmenty) leżące wewnątrz tego trójkąta. Dla **każdego** takiego piksela uruchamiany jest Fragment Shader, który zwraca jego końcowy kolor w formacie RGBA.

### Z czego składa się `boid.frag` w Etapie 2:
1. **Deklaracja wersji GLSL** w pierwszej linii: `#version 430 core`.
2. **Zmienna wyjściowa koloru:** deklaracja `out vec4 ...` (np. `fragColor`) reprezentująca kanały `(R, G, B, A)` w zakresie od `0.0` do `1.0`.
3. **Funkcja `main()`:** przypisuje wybrany, kontrastowy kolor (np. jasny cyjan albo ciepłą biel, żeby dobrze odcinał się od ciemnogranatowego tła z Etapu 1).

> **Na przyszłość (Etap 6):** Vertex Shader może przekazać do Fragment Shadera dodatkową zmienną (np. `out vec3 vColor;` w `.vert` i odpowiadające jej `in vec3 vColor;` w `.frag`), aby każdy boid miał inny kolor zależny od prędkości lub kierunku lotu.

---

## 4. Jak definiuje się geometrię pojedynczego boida?

W OpenGL nie ma funkcji „narysuj trójkąt” ani „narysuj strzałkę” — kształt definiujesz jako **płaską tablicę współrzędnych wierzchołków** (`float`) ułożonych w trójkąty (każde 3 wierzchołki = 1 trójkąt przy trybie `GL_TRIANGLES`).

### Złota zasada orientacji boida (oszczędzi Ci kłopotów w Etapie 3!)
Zdefiniuj lokalny kształt boida:
1. **Wyśrodkowany wokół punktu `(0, 0)`** — bo wokół `(0, 0)` będziemy obracać trójkąt w kierunku lotu!
2. **Z dziobem skierowanym w prawo — wzdłuż dodatniej osi `+X`:**
   - **Dlaczego `+X`?** Ponieważ funkcja `atan(vel.y, vel.x)` w GLSL daje kąt `0` dokładnie dla kierunku `(1, 0)` (w prawo). Jeśli dziób boida patrzy w `+X`, obrót o kąt `atan(vel.y, vel.x)` ustawi go idealnie w stronę wektora prędkości bez ręcznych poprawek o `±90°`!

```
          (-0.6, +0.5)  ← lewe skrzydło
              |\
              | \
              |  \
       (0,0)  | · +---→ (+1.0, 0.0)  ← dziób (+X)
              |  /
              | /
              |/
          (-0.6, -0.5)  ← prawe skrzydło
```

### Przykładowe proporcje 3 wierzchołków (smukły grot/trójkąt):
- **Wierzchołek 1 (dziób):** `(+1.0, 0.0)`
- **Wierzchołek 2 (lewy tył):** `(-0.6, +0.5)`
- **Wierzchołek 3 (prawy tył):** `(-0.6, -0.5)`

*(Kolejność: dziób → lewy tył → prawy tył idzie przeciwnie do ruchu wskazówek zegara, czyli **CCW** — to domyślny kierunek przedniej ściany trójkąta w OpenGL.)*

Zauważ, że w pamięci komputera to zaledwie **6 liczb `float`** ułożonych jedna za drugą: `[x0, y0, x1, y1, x2, y2]`, czyli `24` bajty!
- Rozmiar jednego wierzchołka (`stride`): `2 * sizeof(float)` = `8` bajtów.
- Liczba składowych na wierzchołek (`size`): `2` (bo `vec2`).
- Przesunięcie początku (`offset`): `0`.

*(Wariant opcjonalny: jeśli kiedyś zechcesz boida w kształcie „samolociku z wcięciem z tyłu”, definiujesz go z 2 trójkątów = 6 wierzchołków, ale na start 1 trójkąt = 3 wierzchołki jest idealny.)*

---

## 5. Jak to spiąć krok po kroku w `src/main.cpp` (strategia 2A → 2B)

Żeby od razu wyłapać ewentualny błąd (zamiast zgadywać, czy winny jest shader, VAO czy macierz projekcji), podziel Etap 2 na **dwa krótkie kroki**:

### Krok 2A — Najpierw zobacz trójkąt w czystym NDC (bez macierzy)
1. Utwórz pliki `shaders/boid.vert` i `shaders/boid.frag` (w `.vert` chwilowo przepisz `aPos` bezpośrednio do `gl_Position`, np. mnożąc przez `0.3`, żeby trójkąt nie zajmował całego ekranu).
2. W `src/main.cpp` (już **po** `gladLoadGLLoader`):
   - wczytaj oba pliki przez `shader::loadShaderSource(...)`,
   - skompiluj je przez `shader::compileRenderShader(...)` i zlinkuj przez `shader::linkProgram(...)`,
   - sprawdź, czy uchwyt programu `!= 0`.
3. Skonfiguruj geometrię na GPU (raz przed pętlą `while`):
   - zdefiniuj tablicę 6 `float`-ów dla 3 wierzchołków boida,
   - wygeneruj i podepnij **VAO** (`glGenVertexArrays`, `glBindVertexArray`),
   - wygeneruj i podepnij **VBO** (`glGenBuffers`, `glBindBuffer(GL_ARRAY_BUFFER, ...)`),
   - wyślij tablicę wierzchołków na GPU (`glBufferData` z flagą `GL_STATIC_DRAW`),
   - skonfiguruj slot `0` przez `glVertexAttribPointer` (`index = 0`, `size = 2`, `type = GL_FLOAT`, `normalized = GL_FALSE`, `stride = 2 * sizeof(float)`, `pointer = (void*)0`),
   - **włącz slot `0`** przez `glEnableVertexAttribArray(0)` (bez tej linii ekran będzie pusty!).
4. W pętli `while` (zaraz po `glClear(GL_COLOR_BUFFER_BIT)`):
   - aktywuj program (`glUseProgram`),
   - podepnij VAO (`glBindVertexArray`),
   - wywołaj `glDrawArrays(GL_TRIANGLES, 0, 3)`.
5. Przy zamknięciu (przed `glfwDestroyWindow` / `glfwTerminate`):
   - usuń VAO (`glDeleteVertexArrays`), VBO (`glDeleteBuffers`) i program (`glDeleteProgram`).

**Sukces Kroku 2A:** Widzisz na środku okna kolorowy trójkąt (lekko spłaszczony/rozciągnięty przy zmianie proporcji okna, bo jeszcze nie ma projekcji).

### Krok 2B — Dodanie projekcji ortogonalnej (`glm::ortho`)
1. Dołącz w `src/main.cpp` nagłówki GLM: `<glm/glm.hpp>`, `<glm/gtc/matrix_transform.hpp>`, `<glm/gtc/type_ptr.hpp>`.
2. Zbuduj macierz ortogonalną dla świata w pikselach za pomocą `glm::ortho(0.0f, static_cast<float>(fbWidth), 0.0f, static_cast<float>(fbHeight))` — dzięki niej lewy dolny róg okna ma współrzędne `(0, 0)`, prawy górny `(width, height)`, a trójkąt **nie rozciąga się** przy zmianie kształtu okna!
3. W `boid.vert` dodaj `uniform mat4 uProjection;` oraz testową pozycję i skalę w pikselach (pamiętaj: bez skali trójkąt `[-0.6, +1.0]` w świecie `800×600` miałby szerokość 1.6 piksela! Przeskaluj go np. razy `25.0` i przesuń na środek `(400, 300)`).
4. W `src/main.cpp` pobierz lokalizację uniformu przez `glGetUniformLocation` i wyślij macierz przez `glUniformMatrix4fv` (wskaźnik do danych macierzy GLM uzyskasz przez `glm::value_ptr(projection)`). Pamiętaj, by aktualizować macierz projekcji, gdy zmieni się rozmiar okna!

---

## Kryteria ukończenia Etapu 2

- [ ] `boids.exe` bezbłędnie wczytuje, kompiluje i linkuje `shaders/boid.vert` oraz `shaders/boid.frag` (brak błędów w konsoli i w OpenGL Debug Callback).
- [ ] Na środku granatowego okna wyświetla się wyraźny trójkąt (boid) skierowany dziobem w prawo (`+X`).
- [ ] Po zmianie rozmiaru okna (rozciągnięciu w pionie lub poziomie) trójkąt zachowuje poprawne proporcje dzięki `glm::ortho`.
- [ ] Zasoby GPU (VAO, VBO, program) są poprawnie zwalniane przy zamykaniu aplikacji.
