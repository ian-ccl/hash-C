# #C

#C es un lenguaje de programación de sintaxis familiar a C que se transpila a
C++. El compilador incluye análisis léxico, sintáctico y semántico; el
compilador C++ realiza la compilación nativa final.

> **Estado:** proyecto en desarrollo. La guía describe las características
> implementadas actualmente; no pretende ser una especificación completa de
> C ni de C++.

## Contenido

- [Requisitos y compilación](#requisitos-y-compilación)
- [Compilar un programa](#compilar-un-programa)
- [Sintaxis del lenguaje](#sintaxis-del-lenguaje)
- [Tipos y valores](#tipos-y-valores)
- [Control de flujo](#control-de-flujo)
- [Funciones y llamadas](#funciones-y-llamadas)
- [Módulos y APIs](#módulos-y-apis)
- [Directivas del compilador](#directivas-del-compilador)
- [Biblioteca de ejecución](#biblioteca-de-ejecución)
- [Diagnósticos y limitaciones](#diagnósticos-y-limitaciones)
- [Pruebas](#pruebas)

## Requisitos y compilación

Se necesita un compilador C++ compatible con C++20 para compilar HCC. Para
compilar un programa #C, HCC invoca `g++` en modo C++23.

Desde la raíz del repositorio:

```sh
mkdir -p build
g++ -std=c++20 src/main.cpp libs/transcode/transcode.cpp -o build/hcc
```

El ejecutable generado está en `build/hcc`.

## Compilar un programa

HCC recibe como primer argumento la ruta del archivo `.hc`:

```sh
build/hcc ruta/al/programa.hc
```

El compilador transpila los módulos necesarios y llama a `g++`. Por defecto,
el ejecutable nativo se escribe como `a.out` en el directorio de trabajo
actual. Para ejecutarlo:

```sh
./a.out
```

Ejemplo mínimo (`hola.hc`):

```#C
fn main(char[][] args) void {
    std:printfln("Hola, #C");
}
```

El directorio de trabajo afecta a dónde se escriben los artefactos generados;
las rutas de `@import` y `@embed` se resuelven respecto al archivo que contiene
cada directiva.

### Opciones del compilador

| Opción | Efecto |
| --- | --- |
| `--cpp` | Genera los archivos C++ intermedios y termina sin invocar el compilador nativo. |
| `--obj` | Pasa `-c` a `g++` para producir archivos objeto en lugar de enlazar un ejecutable. |
| Otros argumentos | Se pasan a `g++`, por ejemplo `-o programa` o `-Wall`. |

Para inspeccionar el C++ generado:

```sh
build/hcc hola.hc --cpp
```

Los archivos generados se dejan en el directorio de trabajo. Una compilación
nativa exitosa limpia los archivos C++ temporales que HCC crea.

## Sintaxis del lenguaje

Los bloques se delimitan con `{` y `}`. Las declaraciones de variables,
campos, `typedef` y expresiones completas terminan con `;`. No se requiere un
punto y coma después de la llave final de una función; en `struct`, `cstruct`
y `enum` es opcional.

Los comentarios siguen la sintaxis de C:

```#C
// Comentario de una línea.

/*
   Comentario
   multilínea.
*/
```

Los literales incluyen enteros decimales y con prefijo binario (`0b`), octal
(`0o`) o hexadecimal (`0x`), flotantes, caracteres y cadenas:

```#C
42
0b101010
0o52
0x2A
3.14
'x'
'\n'
"texto"
"línea\nsiguiente"
```

Las cadenas y los caracteres se transpilan como literales de C++; para las
secuencias de escape se aplica la sintaxis de esos literales.

## Tipos y valores

### Tipos básicos

| Tipo | Representación de ejecución |
| --- | --- |
| `int` | `hc::ptrdiff_t` |
| `uint` | `hc::size_t` |
| `float` | `double` |
| `bool` | `bool` |
| `char` | `char` |
| `ubyte` | byte sin signo (`hc::ubyte`) |
| `ibyte` | byte con signo (`hc::ibyte`) |
| `void` | `void` |

`ubyte` e `ibyte` son envoltorios de byte, no alias directos de `unsigned
char` y `signed char`.

### Tipos compuestos

Los modificadores se aplican al tipo que los precede:

| Forma | Significado |
| --- | --- |
| `T*` | Puntero a `T`. |
| `T[]` | Slice de `T`, con puntero y longitud. |
| `T[N]` | Array de `T` con tamaño fijo `N`. |
| `T[*]` | Cursor de iteración de `T`; se usa principalmente con `iter`. |
| `T!` | Tipo constante. |
| `T@` | Tipo atómico. |
| `fn_value(A, B) R` | Función que recibe `A` y `B` y devuelve `R`. |

Se pueden combinar y anidar; por ejemplo, `char[][]` es un slice de slices de
caracteres y `int*!` es un puntero constante. Los punteros y los slices de #C
se representan con tipos de la biblioteca `hc` y no equivalen en todos los
aspectos a los punteros y arrays nativos de C++.

Los tipos función se escriben con `fn_value`, una lista de tipos de argumento
y, después del paréntesis, el tipo de retorno:

```#C
fn_value(int, int) bool predicate;
fn_value() uint get_count;
```

Se transpilan a `hc::function<R(A, B)>` (un alias de `std::function`) y se
pueden invocar como una función normal. Por ejemplo, un parámetro de tipo
función puede llamarse desde el cuerpo:

```#C
fn apply(fn_value(int, int) bool predicate, int left, int right) bool {
    return predicate(left, right);
}
```

`typeof(expresión)` permite usar el tipo inferido de una expresión. `sizeof`
y `alignof` aceptan un tipo, con paréntesis opcionales:

```#C
int value = 10;
typeof(value) copy = value;

uint bytes = sizeof(int);
uint alignment = alignof(typeof(value));
```

### Variables y constantes

El tipo precede al nombre. Una declaración puede incluir un inicializador:

```#C
int count;
float ratio = 0.5;
char! newline = '\n';
uint[3] values;
```

Las variables locales se limitan a su bloque. Los arrays de tamaño fijo
exponen `size`, `ptr` y acceso por índice; los slices exponen `size` y `ptr`.
El acceso a índices se escribe `values[i]`.

Los literales de array indican el tipo de elemento y una lista no vacía de
valores. La longitud se infiere del número de elementos:

```#C
uint[3] values = array uint[10, 20, 30];
```

Todos los elementos deben ser compatibles con el tipo declarado. El literal
produce un array de tamaño fijo y puede pasarse directamente como expresión.

### `struct`, `cstruct` y `enum`

`struct` declara un agregado no copiable; `cstruct`, uno copiable:

```#C
struct Person {
    char[] name;
    uint age;
}

cstruct Point {
    float x;
    float y;
}
```

Los campos requieren `;`. Los miembros se consultan con `.` y, a través de un
puntero, con `->`.

Un `enum` crea un tipo propio:

```#C
enum Color {
    Red,
    Green,
    Blue
}
```

Los enumeradores se declaran en el namespace global por defecto. Los nombres
pueden ser cualificados cuando se declaran así.

Los valores de agregados se construyen en orden de campos usando `make`:

```#C
Point origin = make Point{0.0, 0.0};
```

### Alias y tipos C++ externos

`typedef` introduce un alias; el nombre nuevo va antes del tipo existente:

```#C
typedef Count uint;
Count total = 0;
```

`extern_type` registra un tipo que define C++:

```#C
@c++
#include <string>
@c++end

extern_type Text std::string;
extern_type size_t;
```

Con un tipo C++ explícito, el alias se transpila a esa grafía. Si se omite, se
usa el nombre declarado. `extern_type` no incluye encabezados ni define el
tipo: el código C++ correspondiente debe estar disponible.

## Control de flujo

Las condiciones de `if`, `while` y `do` deben tener tipo escalar:

```#C
if (ready and count > 0) {
    count--;
} else {
    count = 0;
}

while (count < 10) {
    count++;
}

do {
    count--;
} while (count > 0);
```

El bucle `for` admite inicializador, condición e incremento opcionales:

```#C
for (int i = 0; i < 10; i++) {
    process(i);
}
```

`break` y `continue` solo se permiten dentro de bucles.

`iter` recorre una expresión cuyo resultado es un array o slice. Declara un
cursor `T[*]` cuyo `ptr` apunta al elemento actual y cuyo `idx` es su índice.
La expresión puede ser una variable, un literal, una llamada o una expresión
compuesta:

```#C
uint[] values;
iter (values on uint[*] item) {
    std:printfln("%u: %u", item.idx, *item.ptr);
}

iter (array uint[4, 5, 6] on uint[*] item) {
    process(*item.ptr);
}
```

Cuando el iterable no es un nombre de variable, el código generado lo evalúa
una sola vez y lo guarda en un temporal `_4temp4iter_N`; `N` aumenta según el
orden de generación de los bucles `iter`.

`defer` registra un bloque para ejecutarlo al salir de su scope. Varios
bloques diferidos se ejecutan en orden inverso al registro:

```#C
fn example() void {
    defer {
        cleanup();
    }
    work();
}
```

## Funciones y llamadas

La forma general es `fn nombre(parámetros) tipo_retorno`. Una declaración
puede ser una definición o un prototipo:

```#C
fn add(int a, int b) int {
    return a + b;
}

fn external_operation(uint value) bool;
```

`return expresión;` devuelve un valor y `return;` termina una función `void`.
El punto de entrada es:

```#C
fn main(char[][] args) void {
    std:printfln("argumentos: %u", args.size);
}
```

### Namespaces y mensajes

Los nombres cualificados usan `:`; por ejemplo, `math:sqrt(value)`. Este es
también el formato usado para nombres de funciones de módulos.

`send` es azúcar sintáctico para llamar a una función con nombre cualificado.
La variante con resultado declara una variable local:

```#C
send Person:move &source, &destination;
send Person:id[id] &person;
```

La segunda forma equivale conceptualmente a `auto id = Person:id(&person)`.
Los argumentos se escriben separados por comas.

### Funciones variádicas

Una función variádica debe tener al menos un parámetro con nombre antes de
`...`. Puede usar `va_list`, `va_start`, `va_arg`, `va_copy` y `va_end`:

```#C
fn sum(int count, ...) int {
    va_list args;
    va_start(args, count);
    int total = 0;
    for (int i = 0; i < count; i++) {
        total += va_arg(args, int);
    }
    va_end(args);
    return total;
}
```

El llamador y la función deben acordar los tipos de los argumentos
variádicos, igual que en C.

## Operadores

| Categoría | Operadores |
| --- | --- |
| Aritméticos | `+`, `-`, `*`, `/`, `%` |
| Comparación | `==`, `!=`, `<`, `<=`, `>`, `>=`, `is`, `isnt`, `isnot` |
| Lógicos | `&&`, `\|\|`, `!`, `and`, `or`, `not` |
| Bit a bit | `&`, `\|`, `^`, `~`, `<<`, `>>`, `xor` |
| Asignación | `=`, `+=`, `-=`, `*=`, `/=`, `%=` |
| Incremento/decremento | `++`, `--` |
| Otros | `? :`, `*` (desreferencia), `&` (dirección), `.` y `->` |

`is` equivale a `==`; `isnt` e `isnot` equivalen a `!=`. `and`, `or` y `not`
son formas alternativas de los operadores lógicos. `xor` es XOR bit a bit.
La precedencia sigue la jerarquía de operadores del parser; usa paréntesis
cuando quieras hacer explícito el agrupamiento.

Los casts tienen la forma `cast Tipo {expresión}`:

```#C
uint positive = cast uint {signed_value};
```

## Módulos y APIs

Un módulo es un archivo `.hc`. `@import nombre` importa el archivo
`nombre.hc` relativo al directorio del archivo que hace la importación:

```text
proyecto/
├── main.hc
└── math.hc
```

```#C
// main.hc
@import math

fn main(char[][] args) void {
    std:printfln("%i", math:add(2, 3));
}
```

El módulo puede publicar prototipos en un bloque `module api`; los imports
ponen esas declaraciones a disposición del módulo que importa:

```#C
// math.hc
module api {
    fn math:add(int a, int b) int;
}

fn math:add(int a, int b) int {
    return a + b;
}
```

Las definiciones de implementación siguen estando en el módulo importado.
HCC detecta imports circulares. El análisis semántico también reporta
prototipos incompatibles y definiciones repetidas dentro de una unidad
traducida.

## Directivas del compilador

### Código C++: `@c++`

El bloque hasta `@c++end` se copia como C++:

```#C
@c++
#include <cmath>
@c++end
```

Este bloque es opaco para el parser de #C. El compilador nativo valida su
sintaxis y sus dependencias.

### Embebido de archivos: `@embed`

`@embed ruta on nombre` lee un archivo binario y genera una variable global
`static constexpr hc::array<hc::ubyte, len> nombre = {...};`.
La ruta puede ir entre comillas (necesario si contiene espacios) y se resuelve
relativa al archivo `.hc` que contiene la directiva:

```#C
@embed "assets/logo.bin" on logo
```

La variable queda visible para el analizador semántico y puede leerse por
índice o recorrerse con `iter`. El archivo debe existir y contener al menos
un byte.

### Templates: `@template` y `@implement`

Los templates son macros de texto expandidas durante la preparación de los
módulos. Se declaran con una lista de parámetros y se expanden con
`@implement nombre argumentos...`:

```#C
@template pair : T U <typeonly>
cstruct Pair {
    $T first;
    $U second;
}
@templateend

@implement pair int uint
```

`$T` y `$U` se sustituyen por los argumentos en la definición. Cada
implementación debe proporcionar el número declarado de argumentos. El
modificador `<typeonly>` exige que los argumentos sean tipos reconocidos.
`<strsafe>` evita sustituir los parámetros dentro de literales de string o
carácter.

## Biblioteca de ejecución

El compilador incluye el namespace `std` con funciones de utilidad
implementadas en C++. Las más comunes son:

```#C
std:printf("valor: %i", value);
std:printfln("listo");
```

Los especificadores implementados por `printf` y `printfln` incluyen `%i`,
`%u`, `%f`, `%s`, `%c`, `%b`, `%bi`, `%bu`, `%p` y `%%`. Los argumentos deben
corresponder al especificador: no es una comprobación de formato como la de
una función variádica tipada.

La biblioteca también expone operaciones de entrada/salida, memoria y
terminación del proceso, entre ellas `std:readln`, `std:alloc`, `std:alloc:list`, `std:free`, `std:free:list`, `std:error`, `std:error:set`, `std:exit` y `std:exit:total`. Sus tipos reflejan los wrappers de puntero y
slice de `hc`; consulta `std.tmp.cpp` en el repositorio oficial para las firmas y el comportamiento
actuales.

## Diagnósticos y limitaciones

HCC reporta errores léxicos, sintácticos y semánticos antes de generar C++.
También ejecuta el compilador C++ nativo; los errores de C++ pueden aparecer
cuando se usan bloques `@c++`, tipos externos u operaciones que el análisis de
#C no modela.

El análisis semántico no es un verificador completo de C++. Por ejemplo, no
puede inferir la interfaz de cualquier declaración C++ opaca ni comprobar el
contenido de los bloques `@c++`. El backend y el compilador nativo siguen
siendo parte del contrato de compilación.
