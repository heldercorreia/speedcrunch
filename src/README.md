# SpeedCrunch source

## Module dependencies

Each arrow means "includes headers from". A module only uses the modules below it, and only the tests use `tests`. Analysis from 2026-12-12.

```mermaid
flowchart TD
    main([main.cpp])
    tests[tests]
    app[app]
    gui[gui]
    core[core]
    math[math]
    base[base]

    main --> app
    main --> gui
    main --> core
    main --> base

    tests --> app
    tests --> gui
    tests --> core
    tests --> math
    tests --> base

    app --> gui
    app --> core
    app --> base

    gui --> core
    gui --> math
    gui --> base

    core --> math
    core --> base

    math --> base
```
