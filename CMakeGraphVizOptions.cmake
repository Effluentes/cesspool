# CMake GraphViz configuration for visualizing project architecture.
# Usage:
#   cmake --graphviz=build/graph/cesspool.dot -B build
#   dot -Tsvg build/graph/cesspool.dot -o docs/architecture/dependency_graph.svg

set(GRAPHVIZ_GRAPH_NAME "cesspool_architecture")
set(GRAPHVIZ_GRAPH_HEADER "digraph \"cesspool\" {\n  rankdir=LR;\n  node [shape=box, style=\"rounded,filled\", fillcolor=\"#f5f7fa\", fontname=\"Helvetica\", fontsize=10];\n  edge [color=\"#4a5568\"];\n")

# Focus on domain, runtime, and platform architecture; hide ESP-IDF internal noise.
set(GRAPHVIZ_EXTERNAL_LIBS FALSE)
set(GRAPHVIZ_IGNORE_TARGETS
    "__idf_.*"
    "idf::.*"
    "mbed.*"
    "lwip.*"
    "freertos.*"
    "esp_.*"
    "soc"
    "hal"
    "newlib"
    "pthread"
    "cxx"
    "Catch2.*")
set(GRAPHVIZ_GENERATE_PER_TARGET FALSE)
set(GRAPHVIZ_GENERATE_DEPENDERS FALSE)
