# Export LiteIDE icons

From the repository root, run the exporter against the Qt project to generate the default and grayscale icon sets in the staging directory.

    go run tools/exportqrc/main.go -root liteidex -out build/icons
