#ifndef INCLUDED_POKER_CORE
#define INCLUDED_POKER_CORE 1
#include "Deck.hpp"

class Hand : public Deck
{
public:
    Hand() : Deck() {}
    Hand(const std::vector<Card>& k) : Deck(k) {}
    Hand(const Deck& d) : Deck(d) {}
    
    // First ranking is by type, second is relative within the type - i.e. first will separate Straight, Flush, Full-House, etc. while the double will be a comparable number that ranks all full-houses possible
    std::pair<int, double> evaluateHand(int type_id)
    {
        if(type_id!=0) throw std::runtime_error("Only Standard Poker Hand-Ranking is supported for now (Type ID = 0)");
        std::vector<Deck> subdecks=this->generateSubdecks(5);
        
        int hand_value=1000;
        int fine_value=0.0f;
        Deck best_hand;
        for(const Deck& d : subdecks)
        {
            std::pair<int,double> rating=_rateHand(d);
            if(rating.first<hand_value || (rating.first==hand_value && rating.second>fine_value))
            {
                hand_value=rating.first;
                fine_value=rating.second;
                best_hand=d;
            }
        }
        
        return std::make_pair(hand_value, fine_value);
    }
private:
    std::pair<int,double> _rateHand(const Deck& d)const
    {
        std::vector<int> face_counts=d.countValues();
        int max_val=0, max_idx=-1, num_pairs=0;
        double reduced_value=0.0;
        for(int i=0;i<face_counts.size();i++)
        {
            reduced_value/=1.1;
            if(face_counts[i]>=max_val)
            {
                max_val=face_counts[i];
                max_idx=i;
            }
            if(i!=0 && face_counts[i]==1) reduced_value+=i;
            if(face_counts[i]>1) num_pairs++;
        }
        
        double fine_ranking;
        
        // Flush
        if(_evaluateFlush(d))
        {
            if(fine_ranking=_evaluateStraight(face_counts)) return std::make_pair(0,fine_ranking);
            else
            {
                // Full-House
                if(fine_ranking=_evaluateFullHouse(face_counts)) return std::make_pair(2,fine_ranking); 
                return std::make_pair(3,reduced_value); 
            }
        }
        
        // Full-House
        if(fine_ranking=_evaluateFullHouse(face_counts)) return std::make_pair(2,fine_ranking); 
        
        // Straight
        if(fine_ranking=_evaluateStraight(face_counts)) return std::make_pair(4,fine_ranking);
        
        // Now 3-of-a-kind
        if(max_val==3) return std::make_pair(5,((double)max_idx)+reduced_value);
        
        
        // Some pairs
        if(max_val==2)
        {
            // 2 Pairs
            if(num_pairs>=2)
            {
                double eval=(double)max_idx*16+reduced_value;
                for(int i=max_idx-1;i>0;i--)
                {
                    if(face_counts[i]>1) {eval+=i; break;}
                }
                return std::make_pair(6,eval);
            }
            
            // One pair
            return std::make_pair(7,(double)max_idx+reduced_value);
        }
        
        return std::make_pair(8,reduced_value);
    }
    
    
    bool _evaluateFlush(const Deck& d)const
    {
        bool suite_match=true;
        auto suite=d.get(0).getSuite();
        for(int i=1;i<d.size();i++)
        {
            if(suite!=d.get(i).getSuite()) return false;
        }
        return true;
    }
    
    double _evaluateFullHouse(const std::vector<int>& c)const
    {
        bool has_3=false,has_2=false;
        double eval=0.0;
        for(int i=1;i<c.size();i++)
        {
            if(c[i]==2) {has_2=true; eval+=i;}
            if(c[i]==3) {has_3=true; eval+=(1000.0*i);}
        }
        if(has_2 && has_3) return eval;
        else return 0.0f;
    }
    
    double _evaluateStraight(const std::vector<int>& c, int target_length=5)const
    {
        int chain_length=0;
        bool straight=false;
        int high_straight=-1;
        for(int i=0;i<c.size();i++)
        {
            if(c[i]!=0) chain_length++;
            else chain_length=0;
            if(chain_length>=5)
            {
                straight=true;
                high_straight=i;
            }
        }
        if(straight) return (double)high_straight;
        else return 0.0f;
    }
    
public:
    static std::string nameHand(int h)
    {
        switch(h)
        {
            case 0: return "Straight Flush";
            case 1: return "4-of-a-kind";
            case 2: return "Full-House";
            case 3: return "Flush";
            case 4: return "Straight";
            case 5: return "3-of-a-kind";
            case 6: return "2-Pairs";
            case 7: return "Pair";
            default: return "High-Card";
        }
    }
};

class PokerGame
{
    int num_players=-1;
    Deck* game_deck;
    std::vector<Hand> player_holds;
    Deck common_cards;
public:
    PokerGame(int n)
    {
        num_players=n;
        setup_game();
    }
    ~PokerGame()
    {
        if(game_deck) delete game_deck;
    }
private:
    void setup_game()
    {
        if(num_players<=1) throw std::runtime_error("Too few players!");
        player_holds=std::vector<Hand>();
        for(int i=0;i<num_players;i++) player_holds.push_back(Hand());
        
        game_deck=new CompleteDeck();
        game_deck->triple_shuffle();
        for(int num_cards=0;num_cards<2;num_cards++) // Texas
        {
            for(int i=0;i<num_players;i++) player_holds[i].addCard(game_deck->draw());
        }
        
        std::vector<Card> table; for(int i=0;i<5;i++) table.push_back(game_deck->draw());
        common_cards=Deck(table);
    }
    
public:
    inline const Deck& getTableCards()const {return common_cards;}
    inline const std::vector<Hand>& getPlayerHands()const {return player_holds;}
    void raw_print()
    {
        for(int i=0;i<num_players;i++)
        {
            std::cout << "Player "<<i<<"\n";
            for(int k=0;k<player_holds[i].size();k++) std::cout << "\t" << player_holds[i].get(k).to_string() << "\n";
        }
        std::cout << "-------------------\n";
        for(int i=0;i<common_cards.size();i++)
            std::cout << common_cards.get(i).to_string() <<"\n";
    }
    
    void calculate_print(int type_id=0)const
    {
        std::vector<int> hand_values;
        std::vector<double> fine_values;
        for(int i=0;i<num_players;i++)
        {
            Hand player_hand=Hand(player_holds[i]+common_cards);
            auto hand_ranking=player_hand.evaluateHand(type_id);
            
            hand_values.push_back(hand_ranking.first);
            fine_values.push_back(hand_ranking.second);
            
            std::cout << "Player "<<i<<" ("<<Hand::nameHand(hand_ranking.first)<<","<<hand_ranking.second<<") \n";
            for(int k=0;k<player_holds[i].size();k++) std::cout << "\t" << player_holds[i].get(k).to_string() << "\n";
        }
        std::cout << "------COMMON-------\n";
        for(int i=0;i<common_cards.size();i++)
            std::cout << common_cards.get(i).to_string() <<"\n";
        std::cout << "-------------------\n\n";
        
        // Rank the players (inefficient, but ok since num players<10 usually)
        std::vector<int> final_order;
        while(final_order.size()<num_players)
        {
            int best_player=-1;
            int best_key=1000;
            double best_value=0.0f;
            for(int i=0;i<num_players;i++)
            {
                bool is_done=false;
                for(int& j : final_order) {if(i==j) {is_done=true; break;}}
                if(is_done) continue;
                
                if((hand_values[i]<best_key) || (hand_values[i]==best_key && fine_values[i]>=best_value))
                {
                    best_key=hand_values[i];
                    best_value=fine_values[i];
                    best_player=i;
                }
            }
            if(best_player==-1) throw std::runtime_error("Failed to sort all players. Player has hand worse than 1000 in rank? This should never happen");
            final_order.push_back(best_player);
        }
        
        for(int& i : final_order) std::cout << "Player "<<i<<"\n";
    }
};
#endif
