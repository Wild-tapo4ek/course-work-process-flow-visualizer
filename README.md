# Технологическая схема потоков

Курсовая работа, вариант № 5. Программа открывает окно с пустой графической сценой Qt Widgets. В дальнейшем на сцене будут отображаться делители, смесители и потоки с рециклом.

## Сборка и запуск в Windows

Понадобятся CMake 3.21 или новее, Visual Studio 2022 с компонентами разработки на C++ и Qt 6 для MSVC x64. Выполните команды в PowerShell из папки проекта. Если Qt установлен в другом месте, измените первую строку.

```powershell
$qt = 'C:\Qt\6.8.3\msvc2022_64'
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$qt"
cmake --build build --config Release
& "$qt\bin\windeployqt.exe" --release --no-translations build\Release\FlowScheme.exe
.\build\Release\FlowScheme.exe
```

После первой сборки можно открывать `build\Release\FlowScheme.exe` двойным щелчком. Исходный проект также открывается через `CMakeLists.txt` в Qt Creator с комплектом Qt 6.
