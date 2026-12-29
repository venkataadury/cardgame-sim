#include "Poker.hpp"
#include <iostream>

int main()
{
    
    /*g.raw_print();
    std::cout << "\n";
    Deck composite=g.getTableCards()+g.getPlayerHands()[0];
    std::vector<Deck> subdecks=composite.generateSubdecks(5);
    for(Deck d : subdecks)
    {
        std::cout << "Deck\n";
        for(int i=0;i<d.size();i++) std::cout << "\t" << d.get(i).to_string() << "\n";
    }*/
    
    for(int i=0;i<100000;i++)
    {
        PokerGame g(4);
        g.calculate_print();
    }
    return 0;
}
