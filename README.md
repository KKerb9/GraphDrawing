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

Для старта FaR с координатным методом Ньютона добавьте
`--space euclidean --dim 2 --initial-placement cn --seed 42`.
Вершины занимают центры касающихся дисков треугольной решётки.
Перед округлением CN добавляет вектор со случайным равномерным углом. Его длина
линейно убывает с 1,5 расстояния между центрами до нуля на последнем
обновлении. При одном обновлении длина равна 1,5.
Флаг `--denoise` отключает случайную добавку перед округлением шага Ньютона.
Одинаковый seed задаёт общие стартовые ячейки и порядок выбора вершин для обоих режимов.
По умолчанию выполняется `2 * n * floor(n² / m)` обновлений для графа с рёбрами.
Флаг `--cn-iterations N` задаёт бюджет явно. При `N=0` сохраняются случайная
рассадка по центрам и итоговое масштабирование. При `default` начальная выборка конечна, а ходы разрешены по всей решётке.
При `poly` стартовый участок учитывает пропорции прямоугольника. Ход разрешён,
если диск целиком лежит внутри границы. Итоговый масштаб также учитывает радиус диска.

В произвольной вычислительной размерности CN строит шаг Ньютона в ортонормированном
касательном базисе через метрику, логарифмическое и экспоненциальное отображения
пространства. В евклидовой плоскости сохраняется треугольная решётка. В остальных
случаях центры геодезических шаров образуют разделённое множество: новый центр
добавляется, если расстояние до ближайшего центра достигает диаметра. При свободной
границе масштаб вдоль геодезических из начала координат подбирается сравнением
полной энергии FR при двукратном увеличении и уменьшении. В ограниченной области
сохраняется масштаб построенной упаковки. Для плоской решётки используется
аналитическая формула масштаба.

Флаг `--finiteFrid` включает конечную сетку у CN (в том числе внутри combo).
В свободной евклидовой плоскости стартовый шестиугольник содержит минимум 2n
центров, а ход после округления должен попасть в диапазон осевых индексов
авторского массива. Затем применяется обычное масштабирование FR. В других
геометриях CN фиксирует исходную упаковку: ход, требующий нового центра,
пропускается. Итоговое геодезическое масштабирование сохраняет вершины в пределах
исходного радиуса упаковки. Параметр действует только на инициализацию.

Стратегия `--initialPlacement combo` строит `uniform` и `cn` в выбранном пространстве,
сравнивает полную энергию FaR до оптимизации и выбирает меньшую. При равенстве выбирается CN.
Оба кандидата используют общую границу и один параметр идеальной длины FaR.
Параметры CN задаются через `--iterationsCN N`, `--seedCN S` и `--denoiseCN`.
По умолчанию CN использует общий `--seed`. У детерминированного uniform собственных настроек сейчас нет.

Чтобы сохранить начальную расстановку, добавьте в параметры запуска `--storeInitial`.
В итоговом JSON массив `initialCoords[v]` содержит все координаты вершины `v` до раскладки,
а `initialNodes` — начальные вершины после выбранной проекции для рисунка.
В ноутбуке можно показать начало и результат одного сохранённого запуска рядом:

```python
from gd_experiments import displayTwo, renderInitial, renderRun

displayTwo(renderInitial(mainPath, res, 1), renderRun(mainPath, res, 1))
```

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
\mathcal{O}(1), \text{ Klein}
\end{cases}$
- $\mathcal{O}(\text{Project}) = \begin{cases}
\mathcal{O}(\text{N} \times \text{FinalDim}), \text{ Ortogonal} \\
\mathcal{O}(\text{N} \times \text{Dim}), \text{ Identity} \\
\mathcal{O}(\text{N}), \text{ Poincare} \\
\mathcal{O}(\text{N} \times \text{Dim}), \text{ KleinOrtogonal} \\
\mathcal{O}(\text{C} \times (\text{N} \times \text{Dim} + (\text{N} + \text{M})^2)), \text{ KleinBestView} \\
\end{cases}$
- $\mathcal{O}(\text{ComputeMetrics}) = \mathcal{O}(\text{N} \times \text{FinalDim} + (\text{M} + \text{N}) ^ 2)$
- $\mathcal{O}(\text{Writer}) = \mathcal{O}(\text{N} + \text{M} + \text{FinalDim})$
