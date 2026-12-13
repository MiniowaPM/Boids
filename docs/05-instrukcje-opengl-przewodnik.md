# 05 — Przewodnik po instrukcjach OpenGL używanych w BoidsGPU

Ten dokument wyjaśnia **model działania OpenGL** oraz **wszystkie konkretne funkcje OpenGL 4.3**, których użyjesz w trakcie implementacji `BoidsGPU` — co każda z nich robi, jakie przyjmuje parametry i jak łączy się z pozostałymi.

> Wszystkie sygnatury można w każdej chwili zweryfikować w [docs.gl](https://docs.gl/) (filtr `gl4`).

---

## 1. Jak myśleć o OpenGL? (Model mentalny)

Zanim spojrzysz na pojedyncze funkcje, zrozum **3 fundamenty OpenGL**:

### A. OpenGL to wielka Maszyna Stanów (*State Machine*)
OpenGL nie działa obiektowo w stylu `mesh.draw(shader)`. Zamiast tego posiada globalny **kontekst** z zestawem aktywnych „gniazdek” (*binding points* / *targets*), np.:
- aktualnie aktywny program shaderowy,
- aktualnie podpięte VAO,
- aktualnie podpięty bufor `GL_ARRAY_BUFFER`,
- aktualnie podpięte bufory SSBO w slotach `0, 1, 2, ...`.

Gdy wywołujesz funkcję rysującą lub konfigurującą, operuje ona na tym, **co jest w danym momencie podpięte** do odpowiedniego gniazdka.

### B. Obiekty GPU to tylko numery (`GLuint`)
Twoje dane (wierzchołki, boidy, skompilowane shadery) żyją w pamięci VRAM karty graficznej. Po stronie C++ nigdy nie masz bezpośredniego wskaźnika do pamięci GPU — dostajesz wyłącznie **uchwyt (ID)** typu `GLuint` (zwykła liczba całkowita, np. `1`, `2`, `3`).

### C. Powtarzalny cykl pracy z zasobami
Prawie każdy obiekt OpenGL przechodzi ten sam schemat:
1. **Wygeneruj ID:** `glGen*` (lub `glCreate*`)
2. **Podepnij do gniazdka:** `glBind*`
3. **Skonfiguruj / wyślij dane:** `glBufferData`, `glVertexAttribPointer`, itd.
4. **Używaj w pętli głównej:** `glUseProgram`, `glBindVertexArray`, `glBindBufferBase`, `glDispatchCompute`, `glDrawArraysInstanced`
5. **Usuń przy zamknięciu:** `glDelete*`

---

## 2. Etap 1 — Ekran, czyszczenie i diagnostyka

### `glViewport(GLint x, GLint y, GLsizei width, GLsizei height)`
- **Co robi:** Określa prostokątny obszar okna (w pikselach), na który OpenGL mapuje współrzędne znormalizowane **NDC** (od `-1.0` do `+1.0` w osiach X i Y).
- **Kiedy wywoływać:** Raz przy starcie oraz w callbacku GLFW `glfwSetFramebufferSizeCallback`, gdy użytkownik zmieni rozmiar okna (bez tego obraz po powiększeniu okna będzie ucięty lub rozciągnięty).

### `glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a)`
- **Co robi:** Ustawia w maszynie stanów kolor czyszczenia (wartości z zakresu `0.0f`–`1.0f`, np. ciemny granat `0.05f, 0.07f, 0.12f, 1.0f`). Sama funkcja **nie czyści jeszcze ekranu** — tylko zapamiętuje kolor.

### `glClear(GLbitfield mask)`
- **Co robi:** Czyści wskazane bufory ekranu na starcie każdej klatki.
- **Typowe użycie w 2D:** `glClear(GL_COLOR_BUFFER_BIT);`
- **W 3D dodatkowo:** `glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);` (czyści też bufor głębokości).

### `glGetString(GLenum name)`
- **Co robi:** Zwraca tekstowe informacje o sterowniku GPU (np. `GL_VERSION`, `GL_RENDERER`, `GL_VENDOR`). Przydatne na starcie do potwierdzenia, że naprawdę dostałeś kontekst OpenGL 4.3 na dedykowanej karcie graficznej.

### `glEnable(GL_DEBUG_OUTPUT)` + `glDebugMessageCallback(callback, userParam)` *(OpenGL 4.3!)*
- **Co robi:** Włącza wbudowany w OpenGL 4.3 mechanizm raportowania błędów. Zamiast ręcznie wywoływać `glGetError()` po każdej linijce, sterownik sam wywoła Twoją funkcję callback z czytelnym opisem błędu (np. niepoprawny enum, zły rozmiar bufora, ostrzeżenie wydajnościowe).
- **Wskazówka:** Warto dodać też `glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS)` podczas debugowania — wtedy callback odpala się dokładnie w linii kodu, która spowodowała błąd, co ułatwia stawianie breakpointów.

---

## 3. Etap 2 i 4 — Kompilacja shaderów i uniformy

Shadery to osobne programy w języku **GLSL**, kompilowane przez sterownik GPU w trakcie uruchomienia Twojej aplikacji. Proces przypomina kompilację C++ (`pliki .cpp` → obiekty → linkowanie do programu):

### Tworzenie pojedynczego shadera
1. `GLuint shader = glCreateShader(GLenum shaderType);`
   - Tworzy pusty obiekt shadera wybranego typu:
     - `GL_VERTEX_SHADER` — przetwarza wierzchołki (obrót i pozycjonowanie boida),
     - `GL_FRAGMENT_SHADER` — ustala kolor pikseli,
     - `GL_COMPUTE_SHADER` — wykonuje ogólne obliczenia na GPU (fizyka boidów).
2. `glShaderSource(shader, count, &sourcePtr, nullptr);`
   - Podaje tekst źródłowy GLSL (np. `const char*` wczytany z pliku w `shaders/`).
3. `glCompileShader(shader);`
   - Kompiluje GLSL do kodu maszynowego karty graficznej.
4. `glGetShaderiv(shader, GL_COMPILE_STATUS, &success);`
   - Sprawdza, czy kompilacja się powiodła (`GL_TRUE` / `GL_FALSE`).
5. `glGetShaderInfoLog(shader, bufSize, nullptr, infoLog);`
   - Jeśli `success == 0`, pobiera dokładny komunikat błędu z numerem linii w pliku GLSL! **Zawsze implementuj sprawdzanie logów** — inaczej literówka w shaderze objawi się po prostu czarnym ekranem.

### Łączenie shaderów w program GPU
6. `GLuint program = glCreateProgram();` — tworzy kontener na połączone etapy.
7. `glAttachShader(program, shader);` — podpina skompilowane shadery:
   - dla **programu graficznego**: podpinasz Vertex Shader + Fragment Shader,
   - dla **programu obliczeniowego**: podpinasz **tylko** Compute Shader (nie wolno mieszać Compute z Vertex/Fragment w jednym programie!).
8. `glLinkProgram(program);` — linkuje program (sprawdza m.in. czy wyjścia `out` z Vertex Shadera pasują do wejść `in` we Fragment Shaderze).
9. `glGetProgramiv(program, GL_LINK_STATUS, &success);` + `glGetProgramInfoLog(...)` — obowiązkowe sprawdzenie błędów linkowania.
10. `glDeleteShader(shader);` — po poprawnym linkowaniu pojedyncze obiekty shaderów można bezpiecznie usunąć (program ma już ich zlinkowaną kopię).

### Używanie programu i przekazywanie parametrów (Uniformy)
- `glUseProgram(GLuint program)`
  - Aktywuje wybrany program GPU (graficzny albo obliczeniowy). Wszystkie kolejne wywołania `glUniform*`, `glDispatchCompute` lub `glDraw*` dotyczą tego programu.
- `GLint loc = glGetUniformLocation(program, "uDeltaTime");`
  - Pobiera lokalizację zmiennej `uniform` zdefiniowanej w GLSL.
  - **Zagwozdka:** Jeśli zwraca `-1`, oznacza to literówkę w nazwie **albo** to, że kompilator GLSL zoptymalizował (wyrzucił) nieużywaną zmienną!
- `glUniform1f(loc, val)` / `glUniform1ui(loc, val)` / `glUniform2f(loc, x, y)` / `glUniformMatrix4fv(loc, 1, GL_FALSE, glm::value_ptr(mat))`
  - Wysyła z CPU do aktualnie aktywnego programu (`glUseProgram` musi być wywołane wcześniej!) wartości globalne stałe dla całego wywołania, np. `dt`, liczbę boidów `numBoids`, wagi reguł, rozmiar świata, macierz projekcji `glm::ortho`.

---

## 4. Etap 2 — Geometria bazowego boida (VBO i VAO)

To najczęściej mylone dwa pojęcia przez osoby zaczynające z OpenGL:

| Obiekt | Rozwinięcie | Czym jest naprawdę? |
| :--- | :--- | :--- |
| **VBO** | *Vertex Buffer Object* | Surowa tablica bajtów w VRAM (np. 6 liczb `float` opisujących 3 wierzchołki 2D trójkąta). VBO nie ma pojęcia, czy to są współrzędne 2D, 3D, czy kolory. |
| **VAO** | *Vertex Array Object* | „Przepis / konfiguracja” opisująca, **jak interpretować bajty w VBO** (który atrybut `layout(location = 0)`, ile `float`-ów na wierzchołek, jaki krok `stride` i przesunięcie `offset`). W Core Profile VAO musi być podpięte podczas rysowania! |

### Instrukcje konfiguracji VAO i VBO (raz przy inicjalizacji)
1. `glGenVertexArrays(1, &vao);` + `glBindVertexArray(vao);`
   - Tworzy i aktywuje VAO. Od tego momentu kolejne wywołania `glVertexAttribPointer` i `glEnableVertexAttribArray` zapisują się **wewnątrz tego VAO**.
2. `glGenBuffers(1, &vbo);` + `glBindBuffer(GL_ARRAY_BUFFER, vbo);`
   - Tworzy obiekt bufora i podpina go do gniazdka wierzchołków `GL_ARRAY_BUFFER`.
3. `glBufferData(GL_ARRAY_BUFFER, sizeInBytes, dataPtr, GL_STATIC_DRAW);`
   - Alokuje pamięć na GPU i kopiuje tam tablicę wierzchołków z RAM.
   - Ostatni parametr (`usage`) to podpowiedź dla sterownika, jak często dane będą się zmieniać:
     - `GL_STATIC_DRAW` — wpisane raz przez CPU, czytane wielokrotnie przy rysowaniu (idealne dla stałego kształtu trójkąta boida),
     - `GL_DYNAMIC_DRAW` — często modyfikowane przez CPU i rysowane,
     - `GL_DYNAMIC_COPY` — modyfikowane przez GPU (Compute Shader) i czytane przez GPU (Vertex Shader) — idealne dla naszych SSBO!
4. `glVertexAttribPointer(index, size, type, normalized, stride, pointer);`
   - Najważniejsza funkcja opisująca format danych dla Vertex Shadera. Parametry:
     - `index` — numer odpowiadający `layout(location = index) in ...` w Vertex Shaderze (np. `0`),
     - `size` — liczba składowych na wierzchołek (dla 2D: `2`, bo `vec2(x, y)`),
     - `type` — typ pojedynczej składowej (`GL_FLOAT`),
     - `normalized` — czy konwertować liczby całkowite do `[0, 1]` (dla `GL_FLOAT` zawsze `GL_FALSE`),
     - `stride` — rozmiar **jednego całego wierzchołka w bajtach** (dla `vec2`: `2 * sizeof(float)` — ile bajtów przeskoczyć, żeby trafić na kolejny wierzchołek),
     - `pointer` — przesunięcie (*offset*) pierwszego elementu w bajtach od początku struktury wierzchołka (dla pierwszego pola `(void*)0`).
5. `glEnableVertexAttribArray(index);`
   - **Włącza** dany slot atrybutu w aktywnym VAO. Domyślnie wszystkie atrybuty są wyłączone — zapomnienie tej jednej linijki to klasyczny powód pustego/czarnego ekranu!

---

## 5. Etap 3 i 4 — Bufory SSBO (dane wszystkich boidów na GPU)

**SSBO** (*Shader Storage Buffer Object*) to bufor ogólnego przeznaczenia dostępny w OpenGL 4.3+. Może przechowywać ogromne tablice struktur (megabajty/gigabajty) i pozwala shaderom zarówno na **odczyt**, jak i **zapis**.

### Tworzenie i alokacja SSBO (u nas: 2 bufory Ping-Pong)
1. `glGenBuffers(2, ssbo);` — generuje dwa uchwyty buforów (`ssbo[0]`, `ssbo[1]`).
2. `glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo[i]);` — podpina bufor do gniazdka SSBO.
3. `glBufferData(GL_SHADER_STORAGE_BUFFER, numBoids * sizeof(Boid), initialDataPtr, GL_DYNAMIC_COPY);`
   - Alokuje pamięć VRAM na `numBoids` struktur `Boid`.
   - Dla `ssbo[0]` przekazujesz wskaźnik do wektora początkowych losowych boidów (`boids.data()`).
   - Dla `ssbo[1]` możesz przekazać `nullptr` (alokuje samą pamięć bez kopiowania) albo te same dane początkowe.

### Podpinanie SSBO pod konkretny numer `binding` w shaderze
- `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, GLuint index, GLuint buffer);`
  - **Kluczowa instrukcja łącząca C++ z GLSL!**
  - Jeśli w Compute Shaderze masz:
    - `layout(std430, binding = 0) readonly buffer BoidsIn { ... };`
    - `layout(std430, binding = 1) writeonly buffer BoidsOut { ... };`
  - To w C++ przed `glDispatchCompute` wywołujesz:
    - `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo[readIdx]);`
    - `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, ssbo[writeIdx]);`
  - A przed renderowaniem (gdy Vertex Shader czyta np. z `binding = 0`) podpinasz pod slot `0` właśnie zaktualizowany bufor `ssbo[writeIdx]`!

---

## 6. Etap 4 i 5 — Compute Shader i synchronizacja GPU

### `glDispatchCompute(GLuint num_groups_x, GLuint num_groups_y, GLuint num_groups_z)`
- **Co robi:** Uruchamia aktualnie aktywny Compute Shader (`glUseProgram(computeProgram)`) na GPU w trójwymiarowej siatce grup roboczych (*workgroups*).
- **Jak dobrać argumenty dla 1D tablicy boidów:**
  - Jeśli w `boids.comp` zadeklarowałeś `layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;`, to każda grupa robocza uruchamia równolegle `256` wątków.
  - Aby pokryć `N` boidów, potrzebujesz dzielenia z zaokrągleniem w górę:
    $$\text{num\_groups\_x} = \left\lceil \frac{N}{256} \right\rceil = \frac{N + 255}{256}$$
  - Wywołanie ma wtedy postać: `glDispatchCompute((numBoids + 255) / 256, 1, 1);`.
  - Każdy wątek poznaje swój unikalny indeks boida ze zmiennej `gl_GlobalInvocationID.x` (pamiętaj o strażniku `if (idx >= numBoids) return;`!).

### `glMemoryBarrier(GLbitfield barriers)`
- **Co robi:** Wstawia barierę pamięciową w kolejce poleceń GPU. Wymusza, aby nieskończone jeszcze zapisy do pamięci wykonane przez Compute Shader zostały zakończone i uwidocznione (odświeżenie cache'y GPU), zanim kolejne etapy z nich skorzystają.
- **Jaką flagę stosujemy w `BoidsGPU`:**
  - `glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);` — ponieważ Vertex Shader w Render Passie (oraz Compute Shader w kolejnej klatce) czyta dane właśnie z **SSBO**.
  - *(Uwaga: gdybyś zamiast odczytu z SSBO w Vertex Shaderze używał tego samego bufora jako VBO z atrybutami instancji, potrzebna byłaby flaga `GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT`.)*

---

## 7. Etap 2 i 3 — Rysowanie (Draw Calls)

### `glDrawArrays(GLenum mode, GLint first, GLsizei count)` *(Etap 2 — jeden boid)*
- **Co robi:** Rysuje prymitywy z aktualnie podpiętego VAO przy użyciu aktywnego programu graficznego.
- **Parametry:**
  - `mode` — rodzaj prymitywu, u nas `GL_TRIANGLES` (każde 3 wierzchołki tworzą trójkąt),
  - `first` — indeks startowego wierzchołka (`0`),
  - `count` — liczba wierzchołków do narysowania (dla prostego trójkąta: `3`).

### `glDrawArraysInstanced(GLenum mode, GLint first, GLsizei count, GLsizei instancecount)` *(Etap 3+ — cały rój)*
- **Co robi:** Wykonuje dokładnie to samo co `glDrawArrays`, ale powtarza rysowanie `instancecount` razy (np. `10000` razy) w **jednym poleceniu GPU**.
- **Dlaczego to działa:** Podczas każdego powtórzenia OpenGL automatycznie inkrementuje wbudowaną zmienną `gl_InstanceID` (`0, 1, 2, ..., instancecount - 1`) dostępną w Vertex Shaderze. Vertex Shader używa `boids[gl_InstanceID]` do pobrania indywidualnej pozycji i prędkości każdego boida z SSBO.

---

## 8. Sprzątanie zasobów (po wyjściu z pętli głównej)

Choć system operacyjny zwalnia zasoby po zamknięciu procesu, dobrą praktyką (szczególnie w C++ i przy klasach RAII) jest jawne zwalnianie uchwytów OpenGL przed `glfwTerminate()`:
- `glDeleteVertexArrays(1, &vao);`
- `glDeleteBuffers(1, &vbo);`
- `glDeleteBuffers(2, ssbo);`
- `glDeleteProgram(renderProgram);`
- `glDeleteProgram(computeProgram);`

---

## 9. Ściąga — kolejność instrukcji w jednej klatce

Poniżej skrócona mapa tego, jakie funkcje OpenGL są wywoływane w jednej iteracji pętli `while (!glfwWindowShouldClose(window))`:

1. **Compute Pass (Symulacja):**
   - `glUseProgram(computeProgram)`
   - `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo[readIdx])`
   - `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, ssbo[writeIdx])`
   - `glUniform*` (`dt`, wagi reguł, rozmiar świata, `numBoids`)
   - `glDispatchCompute((numBoids + 255) / 256, 1, 1)`
   - `glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT)`
2. **Render Pass (Rysowanie):**
   - `glClear(GL_COLOR_BUFFER_BIT)`
   - `glUseProgram(renderProgram)`
   - `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo[writeIdx])` *(Vertex Shader czyta świeżo policzony bufor!)*
   - `glUniformMatrix4fv(...)` *(macierz projekcji)*
   - `glBindVertexArray(vao)`
   - `glDrawArraysInstanced(GL_TRIANGLES, 0, 3, numBoids)`
3. **Koniec klatki (GLFW + Ping-Pong):**
   - `glfwSwapBuffers(window)`
   - `glfwPollEvents()`
   - `std::swap(readIdx, writeIdx)`

---

## 10. Checklista debugowania — „dlaczego mam czarny ekran?”

Gdy w OpenGL nic się nie rysuje, w 95% przypadków winny jest jeden z tych punktów:
1. **Brak włączonego atrybutu:** zapomniane `glEnableVertexAttribArray(0)`.
2. **Błąd kompilacji/linkowania shadera:** nie sprawdzono `glGetShaderiv` / `glGetProgramiv` — shader w ogóle się nie skompilował.
3. **Złe współrzędne / brak macierzy projekcji:** wierzchołki lądują poza zakresem NDC `[-1, 1]` (albo trójkąt jest tak mikroskopijny, że nie pokrywa nawet jednego piksela!).
4. **Niezgodność `binding` między C++ a GLSL:** Compute Shader zapisuje do `binding = 1`, ale Vertex Shader czyta z niepodpiętego lub starego slotu.
5. **Brak `glMemoryBarrier`:** migotanie lub zamrożone pozycje boidów.
6. **Rozjazd pamięci `std430`:** rozmiar/wyrównanie struktury `Boid` w C++ nie zgadza się z układem w GLSL (sprawdzaj `static_assert(sizeof(Boid) == 16)` dla 2D!).
7. **Zły `glViewport`:** okno ma rozmiar `1280x720`, ale viewport pozostał nieustawiony lub zerowy.
