# agent-diff

A tiny local history tool for files you do not want to put in Git.

```sh
cmake -S . -B build
cmake --build build

./build/adiff init
./build/adiff track scratch/ notes.txt
./build/adiff snapshot -m "before agent run"
./build/adiff status
./build/adiff diff
./build/adiff log
```

History is stored in `.agent-diff/`. Add that directory to your global or
repository ignore rules if this project itself is under Git.

This MVP stores complete copies of tracked files in each snapshot. Its format is
deliberately plain and local; content deduplication can be added once the workflow
has proved useful.
