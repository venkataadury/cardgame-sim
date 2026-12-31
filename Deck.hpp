#ifndef INCLUDED_POKER_DECK
#define INCLUDED_POKER_DECK 1
#include <iostream>
#include <cstdint>
#include <vector>
#include <random>
#include <algorithm>

#define HEART 0
#define SPADE (1 << 4)
#define CLUB (2 << 4)
#define DIAMOND (3 << 4)

#define HEART_STRING "♥️"
#define SPADE_STRING "♠︎ "
#define CLUB_STRING "♣︎ "
#define DIAMOND_STRING "♦︎ "

#define F_J 11
#define F_Q 12
#define F_K 13
#define F_A 14
#define ACE 1
#define MAX_FACE 13

// A card is stored in 8 bits (xxssvvvv) the first 2 'ss' bits store the suite (4 possible values) and the numeric value of the card (1-13 + 14=1=Ace) is stored in the last 4 bits
class Card
{
    unsigned char card_data;
public:
    Card(int iden) : card_data(iden) {}
    
    inline operator unsigned char() const {return card_data;}
    inline std::string to_string() const
    {
        auto id=(card_data & (3<<4));
        unsigned short int value=(card_data & (0b00001111));
        std::string val=std::to_string(value);
        switch(value)
        {
            case 11:
                val="J";
                break;
            case 12:
                val="Q";
                break;
            case 13:
                val="K";
                break;
            case 14:
            case 1:
                val="A";
                break;
        }
        switch(id)
        {
            case HEART: return HEART_STRING+val;
            case SPADE: return SPADE_STRING+val;
            case CLUB: return CLUB_STRING+val;
            case DIAMOND: return DIAMOND_STRING+val;
            default: return "Unknown";
        }
    }
    
    inline unsigned char getValue() const {return (card_data & (0b00001111));}
    inline unsigned char getSuite() const {return (card_data & (3<<4));}
    inline unsigned char getUID()const {return card_data;}
};

class Deck
{
protected:
    std::vector<Card> deck;
public:
    Deck() {}
    Deck(const std::vector<Card>& cards, bool autoalign=true) {deck=cards; if(autoalign) std::reverse(deck.begin(), deck.end());}
    
    inline size_t size() const {return deck.size();}
    inline void addCard(const Card& c) {deck.push_back(c);}
    
    void shuffle()
    {
        std::vector<Card> res;
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<double> dis(0.0, 1.0);
        
        while(deck.size()>0)
        {
            int idx=(int)(dis(gen)*deck.size());
            res.push_back(deck[idx]);
            deck.erase(deck.begin()+idx);
        }
        deck=res;
    }
    inline void triple_shuffle() {shuffle(); shuffle(); shuffle();}
    
    inline Card draw()
    {
        Card ret=deck.back();
        deck.pop_back();
        return ret;
    }
    inline void burn() {deck.pop_back();}
    inline Card get(int idx)const {return deck[idx];}
    inline bool isEmpty() const {return deck.size()==0;}
    
    Deck operator+(const Deck& d)const
    {
        std::vector<Card> ret=deck;
        for(int i=0;i<d.size();i++) ret.push_back(d.get(i));
        return Deck(ret);
    }
    
    std::vector<int> countValues()const
    {
        std::vector<int> ret; for(int i=0;i<MAX_FACE+1;i++) ret.push_back(0);
        for(const Card& c : deck) ret[c.getValue()-1]++;
        ret[MAX_FACE]=ret[0];
        ret[0]=(ret[0]>0)?1:0;
        return ret;
    }
    
    std::vector<Deck> generateSubdecks(int ncards)const
    {
        if(ncards>deck.size()) return std::vector<Deck>();
        if(ncards==deck.size()) return {(*this)};
        std::vector<Deck> ret=_getSubdecks(ncards, deck);
        return ret;
    }
    
    std::vector<Deck> _getSubdecks(int ncards, const std::vector<Card>& cardopts)const
    {
        if(ncards>cardopts.size()) return std::vector<Deck>();
        else if(ncards==cardopts.size()) return {Deck(cardopts, false)};
        std::vector<Card> subcards; for(int i=1;i<cardopts.size();i++) subcards.push_back(cardopts[i]);
        Deck trivial_deck({cardopts[0]});
        std::vector<Deck> ret;
        std::vector<Deck> subdecks1=_getSubdecks(ncards,  subcards);
        std::vector<Deck> subdecks2=_getSubdecks(ncards-1, subcards);
        for(const Deck& d : subdecks1) ret.push_back(d);
        for(const Deck& d : subdecks2) ret.push_back(d+trivial_deck);
        return ret;
    }
};

class CompleteDeck : public Deck
{
public:
    CompleteDeck() : Deck()
    {
        this->deck={HEART|1, HEART|2, HEART|3, HEART|4, HEART|5, HEART|6, HEART|7, HEART|8, HEART|9, HEART|10, HEART|F_J, HEART|F_Q, HEART|F_K,\
                    SPADE|1, SPADE|2, SPADE|3, SPADE|4, SPADE|5, SPADE|6, SPADE|7, SPADE|8, SPADE|9, SPADE|10, SPADE|F_J, SPADE|F_Q, SPADE|F_K,\
                    CLUB|1, CLUB|2, CLUB|3, CLUB|4, CLUB|5, CLUB|6, CLUB|7, CLUB|8, CLUB|9, CLUB|10, CLUB|F_J, CLUB|F_Q, CLUB|F_K,\
                    DIAMOND|1, DIAMOND|2, DIAMOND|3, DIAMOND|4, DIAMOND|5, DIAMOND|6, DIAMOND|7, DIAMOND|8, DIAMOND|9, DIAMOND|10, DIAMOND|F_J, DIAMOND|F_Q, DIAMOND|F_K};
        std::reverse(deck.begin(), deck.end());
    }
};

#endif
