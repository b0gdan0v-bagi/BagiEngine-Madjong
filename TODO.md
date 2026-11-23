# TODO

The list of known problems and ideas is the **todo store**: the BagiTodo service that holds every entry of the game (area `mahjong`) and of the engine (area `engine`), its status, the plans and the reviews (`engine/tools/todo/CLAUDE.md`). Nothing of it is in this repository. A person reads it on the service's own pages (`python3 engine/tools/todo/todo.py dashboard` gives their address) or through the CLI (`list`, `show`).

To record an idea, run `/todo-add <the idea in a sentence or two>`. `/todo-db` lists and shows entries; `todo-loop` works the entries through in their own branches, and `/todo-merge` merges a finished branch into `main` after a report.
