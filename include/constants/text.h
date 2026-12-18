//#define LANG_COUNT 6
//#define LANG_DEFAULT  0
//#define LANG_JAPANESE 1
//#define LANG_ENGLISH  2
//#define LANG_GERMAN   3
//#define LANG_FRENCH   4
//#define LANG_SPANISH  5
//#define LANG_ITALIAN  6

#define LANG_TO_ZERO_BASED(lang) (lang - 1)

#define TEXT_SLOT_ELEM_FIRST(lang, elementsPerLang, element)    (element + ((lang) * (elementsPerLang)))
#define TEXT_SLOT_LANG_FIRST(lang, elementsPerLang, element) (((lang) * (elementsPerLang)) + element)

// TODO: move these to a better place

#define TEXT_ENTRY_ZERO_BASED(elementsPerLang, lang, element, a, b)                                                                               \
    [(lang) * (elementsPerLang) + (element - 1)] = { .numTiles = (a), .anim = (b), .variant = (element) }
#define TEXT_ENTRY_AT_OFFSET(elementsPerLang, lang, element, a, b)                                                                                  \
    [TEXT_SLOT_ELEM_FIRST(lang, elementsPerLang, element)] = { .numTiles = (a), .anim = (b), .variant = (element) }

#define TEXT_ENTRY_BY_LANG(lang, element, a, b) [lang] = { .numTiles = (a), .anim = (b), .variant = (element) }
#define TEXT_ENTRY_BY_ELEMENT(element, a, b)       [element] = { .numTiles = (a), .anim = (b), .variant = (element) }
#define TEXT_ENTRY_PLAIN(_variant, _numTiles, _anim)                                                                                        \
    {                                                                                                                                      \
        .numTiles = (_numTiles), .anim = (_anim), .variant = (_variant)                                                                    \
    }
