# 06 — Etap 1: Szczegółowy plan implementacji („Hello Window”)

**Cel Etapu 1:** Zbudować minimalną, solidną bazę aplikacji w `src/main.cpp`, która otwiera okno **GLFW** z aktywnym kontekstem **OpenGL 4.3**, ładuje funkcje przez **GLAD**, włącza **OpenGL Debug Output**, wypisuje informacje o GPU w konsoli i czyści ekran wybranym kolorem tła w pętli głównej.

> **Zasada pracy:** Ten dokument opisuje dokładną strukturę, kolejność kroków, sygnatury API oraz pułapki — sam kod w `src/main.cpp` implementujesz samodzielnie.

---

## Krok 0: Jak zbudować projekt w Twoim środowisku (Windows + VS 2022)

Na Twoim komputerze `cmake` nie jest w globalnym `PATH`, ale masz zainstalowane **Visual Studio 2022 Enterprise** (wraz z wbudowanym CMake i kompilatorem MSVC) oraz `git`. Masz dwie wygodne opcje budowania:

1. **Opcja A — bezpośrednio w Visual Studio 2022:**
   - Uruchom VS 2022 → *Otwórz folder lokalny* → wskaż katalog `Boids`.
   - VS automatycznie wykryje `CMakeLists.txt`, pobierze GLFW 3.4 i GLM 1.0.1 przez `FetchContent` i pozwoli uruchamiać target `boids.exe` klawiszem `F5`.
2. **Opcja B — z terminala „Developer PowerShell for VS 2022”:**
   - Konfiguracja: `cmake -S . -B build`
   - Kompilacja: `cmake --build build --config Debug`
   - Uruchomienie: `.\build\Debug\boids.exe`

> **Dobra praktyka Git:** Zanim wygenerujesz folder builda, dodaj w głównym katalogu plik `.gitignore` z wpisami m.in. `build/`, `out/`, `.vs/`, aby nie śledzić w repozytorium pobranych źródeł GLFW/GLM i plików pośrednich.

---

## Architektura `src/main.cpp` — krok po kroku

Podziel kod logicznie na:
1. **Nagłówki i stałe konfiguracyjne** (szerokość, wysokość, tytuł okna).
2. **Funkcje callback** (błędy GLFW, zmiana rozmiaru okna, opcjonalnie OpenGL Debug Output).
3. **Funkcja `main()`** podzielona na 3 fazy: *Inicjalizacja* → *Pętla główna* → *Sprzątanie*.

---

### Krok 1: Dołączenie nagłówków (`#include`)

Kolejność ma krytyczne znaczenie:
1. `<glad/glad.h>` — **ZAWSZE jako pierwszy nagłówek graficzny!**
2. `<GLFW/glfw3.h>` — dopiero po GLAD.
3. Nagłówki standardowe C++ potrzebne do logowania: `<iostream>` (opcjonalnie `<cstdlib>`).

**Pułapka:** Jeśli zamienisz kolejność GLAD i GLFW, kompilacja zatrzyma się na dyrektywie `#error OpenGL header already included` z `glad.h`.

---

### Krok 2: Callbacki pomocnicze (przed `main()`)

Zdefiniuj dwie (lub trzy) krótkie funkcje zwrotne:

#### 2A. Callback błędów GLFW *(bardzo pomocny przy problemach z kontekstem)*
- **Sygnatura wymagana przez GLFW:**
  `void glfwErrorCallback(int error, const char* description)`
- **Zadanie:** Wypisuje kod błędu i opis na `std::cerr`. Rejestrujesz go jeszcze przed `glfwInit()` za pomocą `glfwSetErrorCallback(...)`.

#### 2B. Callback zmiany rozmiaru bufora ramki (*Framebuffer Size*)
- **Sygnatura wymagana przez GLFW:**
  `void framebufferSizeCallback(GLFWwindow* window, int width, int height)`
- **Zadanie:** Wywołuje `glViewport(0, 0, width, height)`, dzięki czemu po rozciągnięciu/zmniejszeniu okna obraz nadal wypełnia cały obszar roboczy.
- **Uwaga:** Przy minimalizacji okna na Windowsie `width` i `height` mogą wynosić `0` — warto zachować to w pamięci na przyszłość (szczególnie w Etapie 2 przy wyliczaniu proporcji macierzy projekcji, by nie dzielić przez `0`!).

#### 2C. Callback błędów OpenGL 4.3 (*Debug Output*) — **gorąco polecany!**
- **Sygnatura wymagana przez OpenGL (Windows!):**
  ```cpp
  void APIENTRY glDebugCallback(
      GLenum source, GLenum type, GLuint id, GLenum severity,
      GLsizei length, const GLchar* message, const void* userParam)
  ```
- **Krytyczna zagwozdka Windows/MSVC:** Makro **`APIENTRY`** (rozwijane na Windowsie do `__stdcall`) jest **obowiązkowe**! Bez niego kompilator MSVC zgłosi błąd niezgodności konwencji wywołania z `GLDEBUGPROC`.
- **Zadanie:**
  - Opcjonalnie odfiltruj komunikaty czysto informacyjne (`if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;`), bo sterowniki NVIDIA potrafią wypisywać informacyjne notatki o alokacji buforów.
  - Wypisz `id` i `message` na `std::cerr`.

---

### Krok 3: Inicjalizacja GLFW i konfiguracja kontekstu OpenGL 4.3

Wewnątrz `main()`:
1. Zarejestruj `glfwSetErrorCallback(...)`.
2. Wywołaj `glfwInit()` i sprawdź wartość zwracaną (`GLFW_FALSE` / `0` oznacza błąd — wypisz komunikat i zwróć niezerowy kod wyjścia, np. `1`).
3. Ustaw wskazówki okna (*Window Hints*) **przed** utworzeniem okna:
   - `glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);`
   - `glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);`
   - `glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);` *(zalecane nowoczesne podejście — Twój GLAD 4.3 obsłuży Core Profile bez problemu, o ile nie wywołujesz starych funkcji OpenGL 1.x)*
   - `glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);` *(**ważne:** bez tej flagi sterownik może nie aktywować `glDebugMessageCallback`!)*
4. Utwórz okno:
   - `GLFWwindow* window = glfwCreateWindow(1280, 720, "BoidsGPU", nullptr, nullptr);`
   - Sprawdź, czy `window != nullptr`. Jeśli nie — wywołaj `glfwTerminate()` i zakończ program z kodem błędu.
5. Ustaw kontekst jako aktywny w bieżącym wątku:
   - `glfwMakeContextCurrent(window);`
6. *(Opcjonalnie)* Włącz V-Sync, żeby pusta pętla nie obciążała GPU w 100% przy 5000 FPS:
   - `glfwSwapInterval(1);`

---

### Krok 4: Inicjalizacja GLAD i weryfikacja GPU

Dopiero **po** `glfwMakeContextCurrent(window)`:
1. Załaduj funkcje OpenGL:
   - `if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))` → jeśli zwróci `0`, posprzątaj (`glfwDestroyWindow`, `glfwTerminate`) i zakończ z błędem.
2. Wypisz w konsoli potwierdzenie z GPU (uwaga: `glGetString` zwraca `const GLubyte*`, do wypisania przez `std::cout` rzutuj na `const char*` lub sprawdź, czy nie jest `nullptr`):
   - `glGetString(GL_VERSION)` — zweryfikuj, że ma wersję `>= 4.3`,
   - `glGetString(GL_RENDERER)` — zweryfikuj, jaka karta graficzna (np. dedykowane GPU vs zintegrowane) została użyta,
   - `glGetString(GL_VENDOR)`.
3. Aktywuj OpenGL Debug Output (jeśli kontekst wspiera debug):
   - Sprawdź flagi kontekstu (`GLint flags = 0; glGetIntegerv(GL_CONTEXT_FLAGS, &flags);`), czy ustawiony jest bit `GL_CONTEXT_FLAG_DEBUG_BIT`.
   - Jeśli tak:
     - `glEnable(GL_DEBUG_OUTPUT);`
     - `glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);`
     - `glDebugMessageCallback(glDebugCallback, nullptr);`
     - `glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);`
4. Ustaw początkowy `glViewport` i podepnij callback zmiany rozmiaru:
   - Pobierz rzeczywisty rozmiar w pikselach przez `glfwGetFramebufferSize(window, &fbWidth, &fbHeight);` *(na ekranach Windows ze skalowaniem 125%/150% rozmiar bufora ramki może różnić się od logicznych 1280×720!)*.
   - Wywołaj `glViewport(0, 0, fbWidth, fbHeight);`.
   - Zarejestruj `glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);`.

---

### Krok 5: Pętla główna (Render Loop) i obsługa wejścia

Dopóki okno nie otrzymało sygnału zamknięcia (`while (!glfwWindowShouldClose(window))`):
1. **Obsługa wejścia (Input):**
   - Sprawdź, czy wciśnięto klawisz Escape: `glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS`.
   - Jeśli tak, poproś o zamknięcie okna: `glfwSetWindowShouldClose(window, GLFW_TRUE)`.
2. **Czyszczenie ekranu (Render):**
   - Ustaw kolor tła przez `glClearColor(r, g, b, 1.0f)` — wybierz wyraźny, nie-czarny kolor (np. ciemny granat `0.06f, 0.09f, 0.15f, 1.0f`), żeby od razu odróżnić poprawnie wyczyszczone okno od błędu OpenGL!
   - Wyczyść bufor koloru: `glClear(GL_COLOR_BUFFER_BIT)`.
3. **Prezentacja i zdarzenia systemu:**
   - `glfwSwapBuffers(window);` — podmienia tylny bufor (na którym rysowaliśmy) z przednim (widocznym na ekranie).
   - `glfwPollEvents();` — przetwarza zdarzenia Windows (ruch myszy, kliknięcie `X`, klawiatura, zmiana rozmiaru). Bez tego system uzna okno za „Brak odpowiedzi”.

---

### Krok 6: Sprzątanie zasobów

Po wyjściu z pętli `while`:
1. `glfwDestroyWindow(window);`
2. `glfwTerminate();`
3. `return 0;`

---

## Kryteria ukończenia Etapu 1 (Definition of Done)

Etap 1 możesz uznać za w 100% zaliczony, gdy spełnisz wszystkie poniższe punkty:

- [ ] Projekt buduje się bez błędów kompilacji i linkowania (GLFW, GLM, GLAD, OpenGL linkują się poprawnie).
- [ ] Po uruchomieniu otwiera się okno o tytule `"BoidsGPU"` wypełnione wybranym, nie-czarnym kolorem tła.
- [ ] W konsoli wypisuje się wersja OpenGL (`4.3` lub wyższa) oraz nazwa Twojej karty graficznej.
- [ ] Zmiana rozmiaru okna (rozciąganie myszą) przebiega płynnie bez artefaktów i zacięć.
- [ ] Klawisz `ESC` oraz przycisk `X` zamykają aplikację czysto (kod wyjścia `0`).
- [ ] *(Test diagnostyki — warto zrobić raz i cofnąć!)* Tymczasowe wywołanie nieprawidłowej funkcji, np. `glEnable(0xFFFF);`, wypisuje czytelny komunikat błędu z `glDebugCallback` w konsoli — to dowód, że Twoja sieć bezpieczeństwa OpenGL 4.3 działa przed przejściem do Etapu 2!
