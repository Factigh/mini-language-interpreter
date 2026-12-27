# TextJedi

A lexical analyzer and an interpreter, written in C, for TextJedi: a small language for editing text by cutting, inserting and replacing.

- `LexicalAnalyzer.c` reads a `.tj` file and writes its tokens to a `.lx` file, one per line.
- `Interpreter.c` reads a `.tj` file and runs it.

The two programs are independent. The interpreter has its own lexer and does not use the `.lx` file.

## Build

```
gcc LexicalAnalyzer.c -o LexicalAnalyzer
gcc Interpreter.c -o Interpreter
```

## Run

Pass the file name without the `.tj` extension.

Windows:

```
.\LexicalAnalyzer example
.\Interpreter example
```

Linux and macOS:

```
./LexicalAnalyzer example
./Interpreter example
```

## Example

`example.tj`:

```
/* TextJedi example */
new text greeting; new text name; new int length;

name := "world";
greeting := "Hello" + " " + name;
length := size(greeting);

output greeting;
output "Length: " + asString(length);
output subs(greeting, 0, 5);
output insert(greeting, 5, ",");
output override(greeting, 6, "there");
output greeting - "Hello ";
output locate(greeting, name, 0) + 1 + 1;
```

Interpreter output:

```
Hello world
Length: 11
Hello
Hello, world
Hello there
world
8
```

First lines of `example.lx`:

```
Keyword(new)
Keyword(text)
Identifier(greeting)
EndOfLine
```

## Language

There are two types: `text` and `int` (unsigned). Variables must be declared before use. Names are case sensitive and can be up to 30 characters long. Statements end with `;` and comments go between `/*` and `*/`.

### Statements

| Statement | Effect |
|---|---|
| `new text title;` | Declares a text variable |
| `new int count;` | Declares an int variable |
| `count := 5;` | Assigns a value |
| `read title from notes;` | Reads `notes.txt` into `title` |
| `write title to notes;` | Writes `title` to `notes.txt` |
| `input title prompt "Title: ";` | Reads a line from the keyboard |
| `output title;` | Prints a value |

### Operators

`+` and `-` can be chained and are evaluated left to right.

| Expression | Result |
|---|---|
| `2 + 3` | `5` |
| `5 - 3` | `2` |
| `"ab" + "cd"` | `"abcd"` |
| `"Hello world" - "wo"` | `"Hello rld"` (removes the first match) |

### Functions

Positions start at 0.

| Call | Result |
|---|---|
| `size("Hello")` | `5` |
| `subs("Hello", 1, 3)` | `"el"` (the end position is not included) |
| `locate("Hello", "l", 0)` | `2` (searches from the given position) |
| `insert("Hello", 5, "!")` | `"Hello!"` |
| `override("Hello", 0, "J")` | `"Jello"` (never makes the text longer) |
| `asString(42)` | `"42"` |
| `asText("42")` | `42` |

If `locate` finds no match, it prints a warning and returns the length of the text.

## Errors

The lexical analyzer reports unknown characters, writes them as `Unknown(.)` and continues. It stops at other errors, such as an unterminated string or comment. The interpreter stops at the first error.

## Limitations

- No conditions, loops or user-defined functions
- No negative integers; a subtraction that would go below zero is an error
- Parentheses are only used for function calls, not for grouping
- Text constants cannot contain a double quote
- `input` reads at most 99 characters
