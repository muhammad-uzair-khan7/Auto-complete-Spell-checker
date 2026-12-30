# Autocomplete and Spell Checker (Wordwise)

A C++17 Data Structures project: an offline Windows application that completes words, checks spelling, and lets you add and delete dictionary words.

## How to run

Double-click `Wordwise.exe` on 64-bit Windows 10 or 11. Keep the `data` folder beside it.

1. Type a word or a sentence. The left panel shows up to five words that start with the last word typed.
2. Click **Check spelling** or press **Enter**. The right panel lists each word that was not found, with up to five similar words.
3. **Add** puts the last word typed into the dictionary. **Delete** removes it. Changes last until the program closes.
4. Double-click an autocomplete suggestion to use it. **Clear** empties the text box.

Uppercase letters become lowercase. Digits, spaces and symbols separate words.

## How to rebuild

Close the application, then run this in the project folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

It uses the compiler in `.tools`, or `g++` (MinGW-w64) from PATH. The same commands by hand:

```text
g++ -std=c++17 -O2 -Wall -Wextra -municode -mwindows -static main.cpp -o Wordwise.exe -lgdiplus -lgdi32 -luser32
g++ -std=c++17 -O2 -Wall -Wextra -static tests.cpp -o tests.exe
tests.exe
```

## Files

| File | Purpose |
|---|---|
| `dictionary.h` | Trie, linked list, edit distance, insertion sort, file loading |
| `main.cpp` | The window and its buttons |
| `tests.cpp` | Tests for the algorithms |
| `data/dictionary.txt` | 5,703 words, one per line |
| `build.ps1` | Builds the application and runs the tests |
| `docs/Approved-Proposal.pdf` | The project proposal |
| `docs/licenses` | Licence texts for the compiler runtime |

## Data structures and algorithms

| Part | Used for |
|---|---|
| Trie (tree) | Exact search and autocomplete |
| Linked list | All words, scanned by the spell checker |
| Arrays | Trie children and edit distance rows |
| Depth-first search | Collecting words below a prefix in alphabetical order |
| Levenshtein edit distance | Finding words within two changes |
| Insertion sort | Ranking suggestions by distance, then alphabetically |

## Limits

A word missing from the dictionary is reported as not found, which does not prove it is misspelled. The program does not check grammar or meaning.
