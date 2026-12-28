# GraphDrawing

Для установки зависимостей выполнить:
```
pip install -r requirements.txt
```

Для работы с визуализатором:
1. Создать бинарь:
```
cmake --build build
```
2. Запустить с нужными параметрами:
```
./build/graph_drawing --help
```
3. Запустить питоновский скрипт для визуализации результата:
```
python3 render.py --help
```

Чтобы сохранить начальную расстановку, добавьте в параметры запуска `--storeInitial`.
В итоговом JSON массив `initialCoords[v]` содержит все координаты вершины `v` до раскладки,
а `initialNodes` — начальные вершины после выбранной проекции для рисунка.
В ноутбуке можно показать начало и результат одного сохранённого запуска рядом:

```python
from gd_experiments import displayTwo, renderInitial, renderRun

displayTwo(renderInitial(mainPath, res, 1), renderRun(mainPath, res, 1))
```

## Сфера

```sh
printf '\n' | ./build/graph_drawing --graph SmallGraph --space spherical --dim 2 --3d --seed 42 --storeInitial --output out/sphere.json
```

Для единичной сферы $S^n$ флаг `--dim n` задаёт внутреннюю размерность.
Точки и касательные векторы имеют $n+1$ координат. Например, $S^2$ можно
показать в 2D или 3D, а $S^1$ — только в 2D. Пустая строка задаёт параметры
политики границы `default`.

На сфере доступны начальная расстановка и раскладка `random` с равномерной
выборкой по сфере. Проекция `orthogonal` использует первые две или три
координаты. `initialCoords` хранит исходные точки, а `nodes` и `metrics`
описывают евклидов рисунок после центрирования и масштабирования.
Поддержка FaR на сфере пока не включена.

## Итоговая асимптотика
Формула для итоговой асимптотики: $$\mathcal{O}(\text{Reader}) + \mathcal{O}(\text{InitialPlacement}) + \mathcal{O}(LayoutAlgoRun) + \mathcal{O}(Project) + \mathcal{O}(ComputeMetrics) + \mathcal{O}(\text{Writer})$$

- $\mathcal{O}(\text{Reader}) = \mathcal{O}(\text{Input}) + \mathcal{O}(\text{M}) + \mathcal{O}(\text{N})$
- $\mathcal{O}(\text{InitialPlacement}) = \begin{cases} 
\mathcal{O}(\text{N} \times \text{Dim}), \text{ random, uniform} \\
\mathcal{O}(\text{N} \times \text{Dim}), \text{ zero}
\end{cases}$
- $\mathcal{O}(\text{LayoutAlgoRun}) = \begin{cases}
\mathcal{O}(\text{N} \times \text{Dim}), \text{ random} \\
\mathcal{O}(\text{SpaceVolume}) + \mathcal{O}(\text{ITERS} \times \text{Dim} \times (\text{N}^2 + \text{M} + \text{N})) \text{ FaR}
\end{cases}$
- $\mathcal{O}(\text{SpaceVolume}) = \begin{cases}
\mathcal{O}(\text{Dim}), \text{ Euclidean} \\
\mathcal{O}(\text{Dim}^3), \text{ Lorentzian} \\
\mathcal{O}(1), \text{ Poincare} \\
\mathcal{O}(1), \text{ Klein, Spherical}
\end{cases}$
- $\mathcal{O}(\text{Project}) = \begin{cases}
\mathcal{O}(\text{N} \times \text{Dim}), \text{ Orthogonal} \\
\mathcal{O}(\text{N} \times \text{Dim}), \text{ Identity} \\
\mathcal{O}(\text{N}), \text{ Poincare} \\
\mathcal{O}(\text{N} \times \text{Dim}), \text{ KleinOrtogonal} \\
\mathcal{O}(\text{C} \times (\text{N} \times \text{Dim} + (\text{N} + \text{M})^2)), \text{ KleinBestView} \\
\end{cases}$
- $\mathcal{O}(\text{ComputeMetrics}) = \mathcal{O}(\text{N} \times \text{FinalDim} + (\text{M} + \text{N}) ^ 2)$
- $\mathcal{O}(\text{Writer}) = \mathcal{O}(\text{N} + \text{M} + \text{FinalDim})$
