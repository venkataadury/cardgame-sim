#include "Poker.hpp"
#include <iostream>

int main()
{
    Card myCard(DIAMOND | 9);
    std::cout << "Card: "<<myCard.to_string()<<"\n";
    
    std::vector<Card> small_deck= {HEART | 4, HEART | 5, HEART | 6, DIAMOND | 7, SPADE | 8, HEART | 9};
    Deck d(small_deck);
    d.triple_shuffle();
    std::cout << "Done\n";
    while(!d.isEmpty())
    {
        std::cout << d.draw().to_string() << "\n";
    }
    std::cout << "\n";
    CompleteDeck cdeck;
    cdeck.triple_shuffle();
    std::cout << "Done\n";
    while(!cdeck.isEmpty())
    {
        std::cout << cdeck.draw().to_string() << "\n";
    }
    return 0;
}
