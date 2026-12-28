# Vensim to XMILE

How XMUtil writes a Vensim `.mdl` model as XMILE. See [XMILE to Vensim](XMILEtoVensim.md) for the other direction.

```
XMUtil model.mdl
```

## Variables

| Vensim | XMILE |
|---|---|
| `Pop = INTEG(births - deaths, 100)` | `<stock>` with `<inflow>`, `<outflow>` and an initial value of 100 |
| A variable that is a rate of a stock | `<flow>` |
| Any other variable | `<aux>` |
| Lookup table | `<aux>` with a `<gf>` |
| `WITH LOOKUP(x, (...))` | Equation `x` with a `<gf>` |
| `tab(x)` | `LOOKUP(tab, x)` |
| `ACTIVE INITIAL(a, b)` | `<eqn>` a, `<init_eqn>` b |
| Units, comment | `<units>`, `<doc>` |
| `INITIAL TIME`, `FINAL TIME`, `TIME STEP` | `<sim_specs>` start, stop and dt |
| `SAVEPER` | `isee:save_interval` |

If the `INTEG` rate is not a simple sum of flows, XMUtil adds one flow named `<stock> net flow` to hold it.

## Arrays

| Vensim | XMILE |
|---|---|
| `Region: North, South, East` | `<dim name="Region">` with three `<elem>` |
| `Wide: (n1-n4)` | `<dim>` with n1, n2, n3, n4 |
| Subrange `Inland: North, East` | A separate `<dim>` with those elements |
| `births[Region] = Pop[Region] * r` | One `<eqn>` for the whole array |
| Several equations for one variable | One `<element>` per array element |
| `rate[Region] = 0.1, 0.2, 0.3` | One `<element>` per value |
| `SUM(Pop[Region!])` | `SUM(Pop[*])` |
| `SUM(Pop[Inland!])` | `SUM(Pop[*:Inland])` |
| `SUM(M[Region, Age!])` | `SUM(M[Region, *])` |
| `VMAX`, `VMIN` | `MAX`, `MIN` |
| `ELMCOUNT(Region)` | `SIZE(Region)` |

Equations written for a subrange are expanded to its elements when the variable has more than one equation:

```
deaths[Inland] = Pop[Inland] * 0.01
deaths[South] = Pop[South] * 0.02
```

```xml
<flow name="deaths">
  <element subscript="North"><eqn>Pop[North]*0.01</eqn></element>
  <element subscript="East"><eqn>Pop[East]*0.01</eqn></element>
  <element subscript="South"><eqn>Pop[South]*0.02</eqn></element>
  <dimensions><dim name="Region"/></dimensions>
</flow>
```

`VECTOR SELECT` becomes an `IF` around `SUM`, `PROD`, `MIN` or `MAX`. Its action must be a constant other than 5.

Check these by hand:

- **Mappings** (`Site: s1, s2 -> Region`) are not written. Equations that rely on one keep the original subscript names.
- **`:EXCEPT:`** is ignored. The general equation is written for every element, so an excepted element appears twice if it has its own equation.
- **`VECTOR ELM MAP` and `VECTOR SORT ORDER`** are written unchanged. They are not XMILE functions.

## Modules

XMUtil picks the structure from the model:

| Vensim model | XMILE |
|---|---|
| Two or more views | One module per view |
| One view or none, two or more groups besides `.Control` | One module per group |
| Otherwise | A single model |

Each module is a `<model>`. The root model holds the `<module>` elements and their connections. A variable is defined in one module; other modules that use it get an input with the same name:

```xml
<module name="Resource View">
  <connect to="Resource_View.Population" from="Population_View.Population"/>
</module>
```

```xml
<stock name="Population" access="input"/>
```

- When groups set the modules, nested groups (`.Physics.Forcing`) become nested modules.
- Variables in no view, or in no group when groups set the modules, go in the root model.
- When views set the modules and a stock's flow is drawn in another view, the stock's module gets a flow named `<stock> flow` set equal to it.
- `--sectors` writes one model with a sector per view or group. `--no-views` uses groups even if there are views. `--flat` ignores both.

## Macros

`:MACRO:` becomes `<macro>`. References such as `Time$` lose the `$`. A macro with the same name as a built-in function is renamed, for example `TREND_1`, along with every call to it.

## Functions

Functions with a direct XMILE equivalent are renamed or have their arguments reordered. The main cases:

| Vensim | XMILE |
|---|---|
| `IF THEN ELSE(c, a, b)` | `IF c THEN a ELSE b` |
| `SMOOTH`, `SMOOTHI` | `SMTH1` |
| `SMOOTH3`, `SMOOTH3I` | `SMTH3` |
| `DELAY1I`, `DELAY3I` | `DELAY1`, `DELAY3` |
| `DELAY FIXED` | `DELAY` |
| `DELAY N`, `SMOOTH N` | `DELAYN`, `SMTHN` |
| `ZIDZ`, `XIDZ` | `SAFEDIV` |
| `INITIAL` | `INIT` |
| `INTEGER` | `INT` |
| `RANDOM UNIFORM`, `RANDOM NORMAL` | `UNIFORM`, `NORMAL` |
| `PULSE`, `PULSE TRAIN` | `IF` expression on `TIME` |
| `SAMPLE IF TRUE` | `IF` expression using `PREVIOUS(SELF, ...)` |
| `QUANTUM(a, b)` | `(b)*INT((a)/(b))` |
| `LOG(a, b)` | `LN(a) / LN(b)` |
| `TIME BASE(a, b)` | `(a + b * TIME)` |

A function XMUtil does not know is written as is, marked `{Untranslated function used}`.

## Diagrams

Positions, stock sizes, bent flow pipes, arrow curves and ghosts are kept. Ghosts become aliases.

## What is lost

- External data calls such as `GET XLS CONSTANTS` are written as a comment, leaving the variable without an equation.
- Data variables get a placeholder graphical function.
- `GAME(x)` becomes `(x)`.
- `:NA:` becomes `-1e+38`.
- The range in `Widget [0,5]` is dropped; the units are kept.
- Equations that cannot be read are skipped and listed in the root model's `<doc>`.
