// =====================================================================
//  prelude.hpp — brings the ORIGINAL assignment code into the web core.
//
//  The file ../original/social_network_ds.cpp is never edited. We include
//  it into this translation unit with its console main() renamed, so every
//  data structure it defines (DynamicArray, LinkedList, Stack, Queue,
//  HashTable, MaxHeap, BST, Trie, bubbleSort, linearSearch) is LITERALLY
//  the same source the assignment ships — not a copy, not a rewrite, and
//  never a JavaScript or STL substitute.
//
//  `socialy_core --console` still runs the original menu application.
// =====================================================================
#pragma once

#define main socialy_legacy_main
#include "../original/social_network_ds.cpp"
#undef main
