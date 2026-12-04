// Neural shading building blocks (docs/designs/neural-radiance-cache-design.md §10): the MLP, its
// loss and its optimizer, and the hash-grid input encoding. Nothing here knows about radiance caching,
// so later neural features can import it as they are.

module Neural;

__include "common/NeuralMlp.slang";
__include "common/NeuralHashGrid.slang";
