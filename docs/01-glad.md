# 01 — GLAD: czym jest, do czego służy i jak z niego korzystać

## 1. Czym jest GLAD?

**GLAD** (_Multi-Language GL/GLES/EGL/GLX/WGL Loader-Generator_) to **generator kodu ładującego funkcje OpenGL** (tzw. _OpenGL function loader_).

W przeciwieństwie do zwykłych bibliotek C/C++, nie instalujesz jednej gotowej binarki GLAD — zamiast tego generujesz pliki źródłowe (`glad.h`, `glad.c` oraz `KHR/khrplatform.h`) dopasowane dokładnie pod konkretną wersję OpenGL, profil i rozszerzenia, których potrzebujesz, a następnie kompilujesz je razem ze swoim projektem.

---

## 2. Dlaczego w ogóle potrzebujemy GLAD? (Najważniejsza zagwozdka!)

**OpenGL nie jest zwykłą biblioteką, lecz specyfikacją.** Rzeczywista implementacja funkcji OpenGL (takich jak `glCreateShader`, `glDispatchCompute`, `glBindBufferBase`) znajduje się w **sterowniku karty graficznej** (NVIDIA, AMD, Intel) zainstalowanym w systemie użytkownika.

Na systemie Windows standardowa biblioteka systemowa `opengl32.dll` eksportuje bezpośrednio jedynie funkcje do **OpenGL 1.1** (z 1997 roku!). Wszystkie nowsze funkcje — w tym wszystko, czego potrzebujemy w OpenGL 4.3 (shadery, VAO, SSBO, Compute Shaders) — nie są znane w momencie kompilacji ani linkowania.

Ich adresy w pamięci trzeba pobrać **w trakcie działania programu (runtime)** ze sterownika GPU za pomocą funkcji systemowej (np. `wglGetProcAddress` na Windowsie, ukrytej wygodnie za `glfwGetProcAddress` z biblioteki GLFW).

Gdybyś chciał to robić ręcznie, musiałbyś dla **każdej** funkcji OpenGL pisać coś takiego:

```cpp
// Ręczne ładowanie jednej funkcji — bardzo uciążliwe dla setek funkcji!
typedef void (*PFNGLDISPATCHCOMPUTEPROC)(GLuint, GLuint, GLuint);
PFNGLDISPATCHCOMPUTEPROC glDispatchCompute =
    (PFNGLDISPATCHCOMPUTEPROC)glfwGetProcAddress("glDispatchCompute");
```

**GLAD robi to automatycznie za Ciebie:**

- w `glad.h` deklaruje wszystkie typy, stałe (`GL_COMPUTE_SHADER`, `GL_SHADER_STORAGE_BUFFER`, itp.) oraz wskaźniki na funkcje OpenGL 4.3;
- w `glad.c` implementuje funkcję `gladLoadGLLoader(...)`, która jednym wywołaniem pobiera ze sterownika adresy wszystkich funkcji OpenGL 4.3 i przypisuje je do wskaźników `gl*`.

Dzięki temu w kodzie C++ możesz po prostu wywoływać `glDispatchCompute(...)` tak, jakby była to zwykła funkcja z nagłówka.

---

## 3. Jak korzysta się z GLAD w kodzie C++?

Użycie GLAD sprowadza się do **trzech żelaznych zasad**:

### Zasada 1: Kolejność `#include`

Plik `<glad/glad.h>` **musi** zostać dołączony **PRZED** `<GLFW/glfw3.h>` (i przed jakimkolwiek innym nagłówkiem używającym OpenGL).

```cpp
#include <glad/glad.h>   // ZAWSZE jako pierwszy!
#include <GLFW/glfw3.h>
```

> **Dlaczego?** `glad.h` sam definiuje nagłówki OpenGL i posiada strażnika `#ifdef __gl_h_ #error ...`. Jeśli `glfw3.h` wczyta wcześniej systemowy `GL/gl.h`, kompilacja zakończy się błędem.

### Zasada 2: Najpierw kontekst OpenGL, dopiero potem GLAD

GLAD potrafi pobrać adresy funkcji **dopiero wtedy**, gdy istnieje aktywny kontekst OpenGL (utworzony przez GLFW i ustawiony jako bieżący).

```cpp
// 1. Inicjalizacja GLFW i wybór wersji OpenGL 4.3
glfwInit();
glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE); // lub COMPAT_PROFILE

// 2. Utworzenie okna i aktywacja kontekstu
GLFWwindow* window = glfwCreateWindow(1280, 720, "BoidsGPU", nullptr, nullptr);
glfwMakeContextCurrent(window);

// 3. Załadowanie wskaźników funkcji OpenGL przez GLAD
if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
    std::cerr << "Nie udało się zainicjalizować GLAD!" << std::endl;
    return -1;
}
```

### Zasada 3: Nigdy nie wywołuj `gl*` przed `gladLoadGLLoader`

Przed załadowaniem GLAD wszystkie wskaźniki funkcji OpenGL mają wartość `nullptr`. Wywołanie np. `glClearColor(...)` przed `gladLoadGLLoader(...)` zakończy się natychmiastowym crashem (_Access Violation / Segmentation Fault_).

---

## 4. GLAD w tym projekcie — aktualny stan i uwagi

W tym repozytorium GLAD jest już wygenerowany i umieszczony w folderze `external/glad/`:

- `external/glad/include/glad/glad.h`
- `external/glad/include/KHR/khrplatform.h`
- `external/glad/src/glad.c`

### Wygenerowana konfiguracja

Z nagłówka `glad.h` wynika, że loader został wygenerowany dla:

- **API:** `OpenGL 4.3` — idealny wybór, ponieważ **OpenGL 4.3** to pierwsza wersja wprowadzająca w standardzie **Compute Shaders** oraz **SSBO (Shader Storage Buffer Objects)**, które są fundamentem symulacji boidów na GPU.
- **Profil:** `compatibility`.

> **Zagwozdka — profil `Core` vs `Compatibility`:**
>
> - **Core Profile** usuwa przestarzałe funkcje OpenGL (np. `glBegin`/`glEnd`) i wymusza nowoczesny pipeline z shaderami oraz VAO. Jest zalecany w nowoczesnych projektach.
> - **Compatibility Profile** zachowuje stare funkcje obok nowoczesnych. Wygenerowany GLAD w wersji `compatibility` również zawiera wszystkie funkcje OpenGL 4.3 (w tym Compute Shaders i SSBO) — zadziała zarówno z kontekstem `GLFW_OPENGL_COMPAT_PROFILE`, jak i `GLFW_OPENGL_CORE_PROFILE` (o ile nie używasz przestarzałych funkcji). Dla porządku w przyszłości można wygenerować GLAD w profilu `core`, ale nie jest to bloker na start.
