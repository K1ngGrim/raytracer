#ifndef MEDIAN_OF_MEDIANS_H
#define MEDIAN_OF_MEDIANS_H

#include <algorithm>
#include <functional>
#include <iterator>

// Auswahl des n-ten Elements mit dem Median-of-Medians-Verfahren von Blum, Floyd, Pratt, Rivest und Tarjan.
// Die Laufzeit ist auch im ungeguenstigsten Fall linear, anders als beim Quickselect mit festem Pivot.
//
// Nach dem Aufruf steht an der Stelle nth das Element, das dort in der nach comp sortierten Folge stuende.
// Davor stehen nur Elemente, die nicht hinter diesem Element einsortiert werden, danach nur Elemente, die
// nicht davor einsortiert werden. Die Reihenfolge innerhalb der beiden Seiten ist beliebig.
//
// Ablauf: Die Elemente werden in Gruppen zu fuenf geteilt und jede Gruppe wird sortiert. Der Median jeder
// Gruppe kommt an den Anfang. Der Median dieser Mediane, rekursiv bestimmt, ist das Pivotelement. Es
// liegt mindestens bei drei Zehnteln der Elemente dahinter und bei drei Zehnteln davor, die Suche
// schrumpft also in jedem Schritt um einen festen Anteil. Dann teilt eine Partition in drei Bereiche
// (kleiner, gleich, groesser als das Pivotelement) die Folge, und die Suche geht in dem Bereich weiter,
// der nth enthaelt.
//
// first, nth, last: Bereich [first, last) mit first <= nth < last
template <class RandomIt, class Compare>
void nth_element_median_of_medians(RandomIt first, RandomIt nth, RandomIt last, Compare comp) {
    using Value = typename std::iterator_traits<RandomIt>::value_type;
    using Difference = typename std::iterator_traits<RandomIt>::difference_type;

    while(true) {
        Difference count = last - first;
        if(count <= 5) {
            std::sort(first, last, comp);
            return;
        }

        // die Mediane der Gruppen zu fuenf Elementen an den Anfang bringen
        Difference groups = (count + 4) / 5;
        for(Difference g = 0; g < groups; ++g) {
            RandomIt begin = first + 5 * g;
            RandomIt end = std::min(begin + 5, last);
            std::sort(begin, end, comp);
            std::iter_swap(first + g, begin + (end - begin) / 2);
        }

        // Pivotelement: Median der Mediane
        RandomIt middle = first + groups / 2;
        nth_element_median_of_medians(first, middle, first + groups, comp);
        Value pivot = *middle;

        // Partition in drei Bereiche: [first, less_end) < pivot, [less_end, greater_begin) = pivot, danach > pivot
        RandomIt less_end = first, i = first, greater_begin = last;
        while(i < greater_begin) {
            if(comp(*i, pivot)) {
                std::iter_swap(i, less_end);
                ++i;
                ++less_end;
            } else if(comp(pivot, *i)) {
                --greater_begin;
                std::iter_swap(i, greater_begin);
            } else {
                ++i;
            }
        }

        if(nth < less_end)
            last = less_end;
        else if(nth >= greater_begin)
            first = greater_begin;
        else
            return;
    }
}

// wie oben mit der Ordnung kleiner
template <class RandomIt>
void nth_element_median_of_medians(RandomIt first, RandomIt nth, RandomIt last) {
    nth_element_median_of_medians(first, nth, last, std::less<typename std::iterator_traits<RandomIt>::value_type>());
}

#endif
