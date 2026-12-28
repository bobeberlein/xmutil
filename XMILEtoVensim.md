# XMILE to Vensim

How XMUtil writes an XMILE model (`.xmile` or `.stmx`) as Vensim `.mdl`. See [Vensim to XMILE](VensimToXMILE.md) for the other direction.

```
XMUtil --to-mdl model.stmx
```

## Variables

| XMILE | Vensim |
|---|---|
| `<stock>` with inflows and outflows | `INTEG(inflows - outflows, initial)` |
| `<flow>`, `<aux>` | Ordinary equation |
| `<gf>` with an equation | `WITH LOOKUP(equation, (...))` |
| `<gf>` without an equation | Lookup table |
| `LOOKUP(tab, x)` or `tab(x)` | `tab(x)` |
| `<units>`, `<doc>` | Units, comment |
| `<sim_specs>` | `INITIAL TIME`, `FINAL TIME`, `TIME STEP`, `SAVEPER` |
| Euler, RK2, RK4 | The same method in the Vensim settings |

A unit defined by an equation is replaced by that equation, because Vensim cannot define one unit in terms of others. Unit aliases are kept.

## Arrays

| XMILE | Vensim |
|---|---|
| `<dim name="Region">` with named elements | `Region: North, South` |
| `<dim name="N" size="3">` | `N: "1", "2", "3"` |
| One equation for the whole array | `births[Region, Age] = ...` |
| `<element subscript="North">` | `el[North] = ...` |
| `Pop` with no subscripts, in an array equation | `Pop[Region, Age]` |
| `SUM(Pop)` | `SUM(Pop[Region!, Age!])` |
| `SUM(Pop[North, *])` | `SUM(Pop[North, Age!])` |
| `SUM(Pop[*:Inland])` | `SUM(Pop[Inland!])` |
| `MIN(Pop[*])`, `MAX(Pop[*])` | `VMIN(Pop[Region!])`, `VMAX(Pop[Region!])` |
| `MEAN(Pop[*])` | `SUM(Pop[Region!]) / ELMCOUNT(Region)` |
| `SIZE(Region)` | `ELMCOUNT(Region)` |

XMILE allows a subscript to be calculated. Vensim does not, so these become `VECTOR ELM MAP` with an offset from the first element:

| XMILE | Vensim |
|---|---|
| `num[2]` | `VECTOR ELM MAP(num["1"], 2 - 1)` |
| `num[N-1]` | `VECTOR ELM MAP(num["1"], N - 2)` |
| `Pop[k, a1]`, with two ages | `VECTOR ELM MAP(Pop[North, a1], (k - 1) * 2)` |

An index outside the array gives whatever Vensim's `VECTOR ELM MAP` returns for it. The conversion fails if a `*` is used on a variable that has no dimension in that position.

## Modules

Vensim has no modules, so they are flattened into one model:

- Each connected input is replaced by the variable that feeds it.
- Each variable keeps its own name. If the name is taken, `_1`, `_2` and so on is added. Names are given out in document order, root model first.
- Each module's first diagram becomes a view named after the module.
- Groups and sectors inside modules are dropped.

For example, module A has `output = input*2` and `local = 1`. Module B has `result = input + local` and `local = 5`. A's input is connected to `rate` in the root model, and B's input to A's `output`:

```
rate = 3
output = rate * 2
local = 1
local_1 = 5
result = output + local_1
```

A module saved in its own file (`<module url="...">`) is loaded from that file. The conversion fails if the file cannot be found. With `--stdio`, paths are relative to the current directory.

A flattened model cannot be written back to XMILE in the same run. Convert to `.mdl` first; converting that file gives one module per view.

## Sectors

In a model without modules, each sector that has a position and size becomes a Vensim view. Elements outside every sector go in one extra view. An arrow between sectors is redrawn from a ghost of its source in the view where it ends. Groups become Vensim groups.

## Macros

`<macro>` becomes `:MACRO:`. Time variables inside it get a `$`, such as `TIME STEP$`. Default arguments are filled in at each call. A macro with no parameters gets an unused one, because Vensim requires at least one.

## Functions

| XMILE | Vensim |
|---|---|
| `IF c THEN a ELSE b` | `IF THEN ELSE(c, a, b)` |
| `SMTH1`, `SMTH3` | `SMOOTH`, `SMOOTH3`, or `SMOOTHI`, `SMOOTH3I` with an initial value |
| `DELAY1`, `DELAY3` | The same, or `DELAY1I`, `DELAY3I` with an initial value |
| `DELAY(x, d)` | `DELAY FIXED(x, d, x)` |
| `PREVIOUS(x, i)` | `DELAY FIXED(x, TIME STEP, i)` |
| `PULSE(v, first, interval)` | `v / TIME STEP * PULSE(first, TIME STEP)`, or `PULSE TRAIN` if it repeats |
| `SAFEDIV` | `ZIDZ`, or `XIDZ` with three arguments |
| `INIT` | `INITIAL` |
| `a MOD b` | `MODULO(a, b)` |
| `PI` | `3.141592653589793` |

These have no Vensim equivalent and are written unchanged, with a warning. Define a Vensim macro for each one used: `AGECOUNT`, `ALLOCATE`, `DERIVN`, `EXPBOUND`, `HISTORY`, `INTERPOLATE`, `LOGISTICBOUND`, `MAXSOFT`, `MINSOFT`, `RUNCUM`.

## Conveyors and queues

A conveyor becomes a stock whose outflow is a `DELAY FIXED` of its inflow, with leakage included. Capacity, inflow limits, sampling, arrest and leak zones are ignored, with a warning.

Queues and ovens are not supported. They are read as ordinary stocks, without a warning.

## Diagrams

Positions, stock sizes, bent flow pipes, arrow curves and aliases are kept. Aliases become ghosts. Text sizes are estimated.

## What is lost

- The non-negative setting on stocks and flows, with a warning. The converted model can go negative.
- Buttons, sliders, graphs and other interface objects.
- Vendor extensions such as `isee:` elements, except the save interval.
