#include "crow_all.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "Poker.hpp"
#define BUY_IN 500
#define TWO_PI 6.28318530718f


enum class GamePhase {
    LOBBY,
    PLAYING,
    GAME_OVER
};

// Random speed generator for C++ simulation
std::mt19937 rng(std::random_device{}());
std::uniform_real_distribution<float> speedDist(0.15f, 0.40f);

struct Player {
    int id;
    std::string name;
    crow::websocket::connection* conn = nullptr;
    bool isHost = false;
    int money = BUY_IN;
    
    std::vector<int> money_stack;
    
    inline bool joined()const {return conn;}
    void changeMoney()
    {
        std::vector<int> stacks; for(int i=0;i<5;i++) stacks.push_back(0);
        int money=this->money;
        if(money>=5) {stacks[0]++; money-=5;}
        if(money>=10) {stacks[1]++; money-=10;}
        if(money>=25) {stacks[2]++; money-=25;}
        if(money>=50) {stacks[3]++; money-=50;}
        if(money>=100) {stacks[4]++; money-=100;}
        while(money>=100)
        {
            money-=100;
            float rtry=speedDist(rng);
            if(rtry<0.17)
            {
                stacks[3]++;
                stacks[2]++;
                stacks[1]+=2;
                stacks[0]++;
            }
            else if(rtry<0.2) stacks[2]+=4;
            else if(rtry<0.25)
            {
                stacks[3]++;
                stacks[2]+=2;
            }
            else stacks[4]++;
        }
        while(money>=50)
        {
            money-=50;
            stacks[3]++;
        }
        while(money>=25)
        {
            money-=25;
            stacks[2]++;
        }
        while(money>=10)
        {
            money-=10;
            stacks[1]++;
        }
        while(money>=5)
        {
            money-=5;
            stacks[0]++;
        }
        money_stack=stacks;
    }
};

struct Sprite {
    unsigned char uid;
    int ownerId;
    float nx=-1,ny=-1;
    float angle=-TWO_PI;
    int visibleTo;    // -1 = all players; >= 0 = only that specific player ID
};

struct SoundEvent {
    float pitch;
    int audibleTo;    // -1 = all players; >= 0 = only that specific player ID
};

// Shared server state
GamePhase currentPhase = GamePhase::LOBBY;
std::vector<Player> players; // Replaces std::map<conn*, Player>
std::vector<Sprite> sprites;
std::vector<SoundEvent> pendingSounds;
std::mutex stateMutex;
int currentTurn=-1; int running_bet=0; int last_raise=-1;
std::vector<bool> in_game;

int nextPlayerId = 0;
const size_t MAX_PLAYERS = 8;
const float ROUND_DURATION = 300.0f;
float timeLeft = ROUND_DURATION;
std::atomic<bool> serverRunning{true};

int getQuadrant(float nx, float ny) {
    int isRight = (nx >= 0.5f) ? 1 : 0;
    int isBottom = (ny >= 0.5f) ? 2 : 0;
    return 1 + isRight + isBottom;
}

int activePlayerCount()
{
    int apc=0;
    for(const auto& p : players)
    {
        if(p.joined()) apc++;
    }
    return apc;
}

void assignHostIfNeeded() {
    bool hasHost = false;
    for (const auto& p : players) {
        if (p.isHost) {
            hasHost = true;
            break;
        }
    }
    if (!hasHost) {
        for (auto& p: players) {
            if (p.joined()) {
                p.isHost = true;
                break;
            }
        }
    }
}


// Broadcasts Phase 1 (LOBBY) or Phase 3 (GAME_OVER) state
void broadcastPhaseState() {
    crow::json::wvalue msg;
    msg["phase"] = (currentPhase == GamePhase::LOBBY) ? "LOBBY" :
                   (currentPhase == GamePhase::PLAYING) ? "PLAYING" : "GAME_OVER";
    msg["maxPlayers"] = MAX_PLAYERS;

    // Build sorted leaderboard for scores/results
    std::vector<Player> sortedPlayers;
    for (const auto& p : players) {
        if (p.joined()) sortedPlayers.push_back(p);
    }
    std::sort(sortedPlayers.begin(), sortedPlayers.end(), [](const Player& a, const Player& b) {
        return a.money > b.money;
    });

    std::vector<crow::json::wvalue> playerList;
    for (const auto& p : sortedPlayers) {
        crow::json::wvalue pJson;
        pJson["id"] = p.id;
        pJson["name"] = p.name;
        pJson["isHost"] = p.isHost;
        pJson["money"] = p.money;
        playerList.push_back(std::move(pJson));
    }
    msg["players"] = std::move(playerList);

    std::string payload = msg.dump();
    for (const auto& p : players) {
        p.conn->send_text(payload);
    }
}

// Broadcasts Phase 2 (PLAYING) state with per-player hidden object filtering
void broadcastPlayingState() {
    // 1. Build shared scoreboard once
    std::vector<Player> sortedPlayers;
    for (const auto& p : players) {
        if (p.joined()) sortedPlayers.push_back(p);
    }
    std::sort(sortedPlayers.begin(), sortedPlayers.end(), [](const Player& a, const Player& b) {
        return a.money > b.money;
    });
    int playerCount = std::max(activePlayerCount(),1); //std::max(1, static_cast<int>(sortedPlayers.size()));

    std::vector<crow::json::wvalue> money;
    for (const auto& p : sortedPlayers) {
        crow::json::wvalue s;
        s["id"] = p.id;
        s["name"] = p.name;
        s["money"] = p.money;
        money.push_back(std::move(s));
    }
    std::string moneyJsonStr = crow::json::wvalue(money).dump();
    constexpr float DRAW_RX=0.7, DRAW_RY=0.525;
    constexpr float X_OFFSET=0.125;
    constexpr float Y_OFFSET=0.225;

    // 2. Build tailored snapshot per connected player
    int currentPlayer=-1;
    for (auto& targetPlayer : players) {
        if (!targetPlayer.joined()) continue;
        currentPlayer++;

        crow::json::wvalue msg;
        msg["phase"] = "PLAYING";
        msg["timeLeft"] = std::max(0.0f, timeLeft);
        msg["money"] = crow::json::load(moneyJsonStr);

        // Filter sprites visible to this player
        std::vector<crow::json::wvalue> visibleSprites;
        std::vector<int> cardno; for(int i=0;i<players.size()+1;i++) cardno.push_back(0);
        for (const auto& sp : sprites) {
            crow::json::wvalue spJson;
            spJson["nx"] = (sp.nx>0)?sp.nx:-1; //(0.4+(cardno[targetPlayer.id+1]++)*0.05);
            spJson["ny"] = (sp.ny>0)?sp.ny:-1; //(targetPlayer.id+1)*0.15;
            spJson["uid"] = (sp.visibleTo == targetPlayer.id || sp.visibleTo == -1)?sp.uid:0;
            spJson["isSecret"] = (sp.visibleTo != -1);
            if(sp.angle>=-0.01) spJson["angle"]=sp.angle;
            else
            {
                int slotDiff = (targetPlayer.id - sp.ownerId + playerCount) % playerCount;
                double angleRad = slotDiff * (TWO_PI / static_cast<double>(playerCount));

                // (Alternative Example B: Fixed 45-degree step per player ID)
                // float angleRad = (targetPlayer.id - sp.ownerId) * 0.785398f;

                spJson["angle"] = angleRad;
            }
            
            // Calculate coordinates
            if(sp.nx>0 && sp.ny>0) {}
            else
            {
                int relative_player=(sp.ownerId-currentPlayer)%playerCount;
                spJson["nx"]=DRAW_RX*(sin((TWO_PI*relative_player)/playerCount+(5*TWO_PI/360.0f)*cardno[sp.ownerId+1])+1)/2.0f+X_OFFSET;
                spJson["ny"]=DRAW_RY*(cos((TWO_PI*relative_player)/playerCount+(5*TWO_PI/360.0f)*cardno[sp.ownerId+1]++)+1)/2.0f+Y_OFFSET;
            }
            
            visibleSprites.push_back(std::move(spJson));
        }
        
        // Draw people's currency
        for(int relative_player=0; relative_player<players.size(); relative_player++)
        {
            std::vector<int> stacks=players[(currentPlayer+relative_player)%players.size()].money_stack; if(!stacks.size()) targetPlayer.changeMoney();
            for(int i=0;i<players.size()+1;i++) cardno[i]=0;
            
            float angle_offset=0;
            for(int i=0;i<stacks.size();i++)
            {
                if(!stacks[i]) continue;
                
                for(int j=0;j<std::min(stacks[i],7);j++)
                {
                    crow::json::wvalue spJson;
                    spJson["nx"]=(DRAW_RX+0.11)*(sin((TWO_PI*relative_player)/playerCount+angle_offset+(2.25*TWO_PI/360.0f)*cardno[targetPlayer.id+1])+1)/2.0f+X_OFFSET+0.0005*j;
                    spJson["ny"]=(DRAW_RY+0.11)*(cos((TWO_PI*relative_player)/playerCount+angle_offset+(2.25*TWO_PI/360.0f)*cardno[targetPlayer.id+1])+1)/2.0f+Y_OFFSET+speedDist(rng)*0.001;
                    spJson["wx"] = 35;
                    spJson["wy"] = 35;
                    spJson["uid"] = -(i+1);
                    visibleSprites.push_back(std::move(spJson));
                    angle_offset+=0.0025;
                }
                cardno[targetPlayer.id+1]++;
            }
        }
        
        
        msg["sprites"] = std::move(visibleSprites);

        // Filter sounds audible to this player
        std::vector<crow::json::wvalue> audibleSounds;
        for (const auto& snd : pendingSounds) {
            if (snd.audibleTo == -1 || snd.audibleTo == targetPlayer.id) {
                crow::json::wvalue sndJson;
                sndJson["pitch"] = snd.pitch;
                audibleSounds.push_back(std::move(sndJson));
            }
        }
        msg["sounds"] = std::move(audibleSounds);

        targetPlayer.conn->send_text(msg.dump());
    }

    pendingSounds.clear();
}

// Helper: Permanently remove a player (used by Resign and Host Force Kick)
void removePlayerPermanently(int targetId, const std::string& reason) {
    // 1. Remove any secret sprites belonging exclusively to this player
    sprites.erase(
        std::remove_if(sprites.begin(), sprites.end(),
            [targetId](const Sprite& sp) { return sp.visibleTo == targetId; }),
        sprites.end()
    );

    // 2. Notify the target player's browser (if connected) and remove them from players
    for (auto it = players.begin(); it != players.end(); ++it) {
        if (it->id == targetId) {
            if (it->conn != nullptr) {
                crow::json::wvalue notice;
                notice["type"] = "removed";
                notice["message"] = reason;
                it->conn->send_text(notice.dump());
            }
            std::cout << "[GAME] Player removed (" << it->name << "): " << reason << "\n";
            players.erase(it);
            break;
        }
    }

    // 3. Reassign host if the host resigned
    assignHostIfNeeded();

    // 4. If no players remain during an active match, end the round cleanly
    if (players.empty() && currentPhase == GamePhase::PLAYING) {
        currentPhase = GamePhase::LOBBY;
    }

    // 5. Broadcast updated state to remaining players
    if (currentPhase == GamePhase::PLAYING) {
        broadcastPlayingState();
    } else {
        broadcastPhaseState();
    }
}

// --- Launch the Game ---
void launchGame(const PokerGame& g)
{
    sprites.clear();
    
    int owner=0;
    for(const auto& held : g.getPlayerHands())
    {
        for(int i=0;i<held.size();i++)
        {
            Sprite sp;
            sp.uid = held.get(i).getUID();
            sp.ownerId = owner;
            sp.visibleTo = owner;
            sprites.push_back(sp);
        }
        owner++;
    }
    currentTurn=0;
    
    // The table
    for(int i=0;i<5;i++)
    {
        Sprite sp;
        sp.uid = 0;
        sp.ownerId = 0;
        sp.visibleTo = -1;
        sp.nx=0.4+i*0.05;
        sp.ny=0.5;
        if(i==3) sp.angle=(65.0f*TWO_PI)/360.0f+speedDist(rng)/16; //turn
        else sp.angle=0.0f;
        sprites.push_back(sp);
    }
    
    
    g.calculate_print();
}

// --- AUTHORITATIVE 60HZ C++ GAME LOOP THREAD ---
void gameLoopThread() {
    using clock = std::chrono::steady_clock;
    auto lastTime = clock::now();
    const auto tickDuration = std::chrono::milliseconds(24);

    while (serverRunning) {
        auto now = clock::now();
        float deltaTime = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;

        {
            std::lock_guard<std::mutex> lock(stateMutex);
            if (currentPhase == GamePhase::PLAYING) {
                timeLeft -= deltaTime;

                // Check Phase 2 -> Phase 3 transition
                if (timeLeft <= 0.0f) {
                    timeLeft = 0.0f;
                    currentPhase = GamePhase::GAME_OVER;
                    pendingSounds.clear();
                    std::cout << "[GAME] Round finished! Transitioning to Phase 3.\n";
                    broadcastPhaseState();
                } else {
                    broadcastPlayingState();
                }
            }
        }

        std::this_thread::sleep_for(tickDuration);
    }
}

void moveTurn()
{
    currentTurn++;
    currentTurn%=players.size();
    while(!in_game[currentTurn]) {currentTurn++; currentTurn%=players.size();}
}

void communicate(std::string msg, std::string sender_name, int to=-1) // -1 = ALL
{
    crow::json::wvalue chatMsg;
    chatMsg["type"] = "chat";
    chatMsg["sender"] = sender_name;
    chatMsg["text"] = msg;
    

    std::string payload = chatMsg.dump();
    int pid=0;
    for (const auto& p : players) {
        if (p.conn != nullptr) {
            if(to==-1 || pid==to) p.conn->send_text(payload);
        }
        pid++;
    }
}

int main() {
    crow::SimpleApp app;
    PokerGame g(2);

    // Start the background 60Hz C++ simulation thread
    std::thread loopThread(gameLoopThread);

    CROW_ROUTE(app, "/")([]() {
        crow::response res;
        res.set_static_file_info("index.html");
        return res;
    });

    CROW_ROUTE(app, "/images/<string>")([](const std::string& filename) {
        crow::response res;
        res.set_static_file_info("images/" + filename);
        return res;
    });

    CROW_ROUTE(app, "/beep.wav")([]() {
        crow::response res;
        res.set_static_file_info("beep.wav");
        return res;
    });

    CROW_WEBSOCKET_ROUTE(app, "/ws")
        .onaccept([&](const crow::request& req, void** userdata) {
            return true;
        })
        .onopen([&](crow::websocket::connection& conn) {
            // Allow connection so client can send "join" (either new or reconnecting)
            std::lock_guard<std::mutex> lock(stateMutex);
            if (currentPhase == GamePhase::LOBBY) {
                broadcastPhaseState();
            }
        })
        .onclose([&](crow::websocket::connection& conn, const std::string& reason, uint16_t code) {
            std::lock_guard<std::mutex> lock(stateMutex);
            for (auto it = players.begin(); it != players.end(); ++it) {
                if (it->conn == &conn) {
                    if (currentPhase == GamePhase::LOBBY) {
                        // In Lobby, remove them completely so their slot frees up
                        players.erase(it);
                        assignHostIfNeeded();
                        broadcastPhaseState();
                    } else {
                        // Mid-game (PLAYING or GAME_OVER): keep their slot, score & ID!
                        it->conn = nullptr;
                        std::cout << "[WS] " << it->name << " disconnected (slot preserved).\n";
                    }
                    break;
                }
            }
        })
        .onmessage([&](crow::websocket::connection& conn, const std::string& data, bool is_binary) {
            auto json = crow::json::load(data);
            if (!json || !json.has("type")) return;

            std::lock_guard<std::mutex> lock(stateMutex);
            std::string type = json["type"].s();

            // --- JOIN OR RECONNECT ---
            if (type == "join") {
                std::string rawName = json.has("name") ? std::string(json["name"].s()) : "";
                if (rawName.length() > 16) rawName = rawName.substr(0, 16);
                if (rawName.empty()) return;

                // 1. Check if a player with this exact name already exists (Reconnect!)
                for (auto& p : players) {
                    if (p.name == rawName) {
                        p.conn = &conn; // Rebind new socket to existing player state

                        crow::json::wvalue welcome;
                        welcome["type"] = "welcome";
                        welcome["yourId"] = p.id;
                        welcome["savedName"] = p.name;
                        conn.send_text(welcome.dump());

                        std::cout << "[WS] " << p.name << " reconnected (ID " << p.id << ")!\n";
                        if (currentPhase == GamePhase::PLAYING) {
                            broadcastPlayingState();
                        } else {
                            broadcastPhaseState();
                        }
                        return;
                    }
                }

                // 2. Otherwise, this is a brand-new player (only allowed in LOBBY)
                if (currentPhase != GamePhase::LOBBY || players.size() >= MAX_PLAYERS) {
                    crow::json::wvalue err;
                    err["type"] = "error";
                    err["message"] = "Game in progress (enter your exact previous name to rejoin) or lobby full.";
                    conn.send_text(err.dump());
                    return;
                }

                Player newPlayer;
                newPlayer.id = nextPlayerId++;
                newPlayer.name = rawName;
                newPlayer.conn = &conn;
                players.push_back(newPlayer);
                in_game.push_back(true);

                assignHostIfNeeded();

                crow::json::wvalue welcome;
                welcome["type"] = "welcome";
                welcome["yourId"] = newPlayer.id;
                welcome["savedName"] = newPlayer.name;
                conn.send_text(welcome.dump());

                broadcastPhaseState();
                return;
            }

            // Find the active player sending this message
            Player* sender = nullptr;
            for (auto& p : players) {
                if (p.conn == &conn) {
                    sender = &p;
                    break;
                }
            }
            if (!sender) return;

            // --- HOST STARTS GAME ---
            if (type == "start_game" && currentPhase == GamePhase::LOBBY && sender->isHost) {
                sprites.clear();
                pendingSounds.clear();
                timeLeft = ROUND_DURATION;
                for (auto& p : players) p.money = BUY_IN;

                currentPhase = GamePhase::PLAYING;
                g=PokerGame(players.size());
                launchGame(g);
                broadcastPlayingState();
            }
            
            // --- Chat Interface ---
            else if (type == "chat" && json.has("text")) {
                std::string text = json["text"].s();

                // Basic sanitization: ignore empty messages and cap length
                if (text.empty()) return;
                if (text.length() > 140) text = text.substr(0, 140);

                /*crow::json::wvalue chatMsg;
                chatMsg["type"] = "chat";
                chatMsg["sender"] = sender->name;
                chatMsg["text"] = text;

                std::string payload = chatMsg.dump();
                for (const auto& p : players) {
                    if (p.conn != nullptr) {
                        p.conn->send_text(payload);
                    }
                }*/
                communicate(text, sender->name);
            }
            
            // --- Place Bet ---
            else if (type == "bet" && json.has("text")) {
                if(sender->id!=currentTurn) return; // Can't place bets when it's not your turn
                std::string text = json["text"].s();

                // Basic sanitization: ignore empty messages and cap length
                if (text.empty()) return;
                if (text.length() > 12) text = text.substr(0, 12);
                try
                {
                    int bet=std::stoi(text);
                    if(bet<running_bet)
                    {
                        communicate("Can't bet below current bet!","System",sender->id);
                        return;
                    }
                    if(bet>running_bet) {last_raise=sender->id; text=sender->name+" RAISES to "+std::to_string(bet);}
                    else {text=sender->name+" MATCHES "+std::to_string(bet);}
                    running_bet=bet;
                } catch(std::exception ex) {return;} // Don't do anything if the bet is not an integer

                moveTurn();
                communicate(text, sender->name);
            }

            // --- GAMEPLAY CLICK ---
            else if (type == "click" && currentPhase == GamePhase::PLAYING) {
                /*if (!json.has("nx") || !json.has("ny")) return;

                float nx = std::clamp(static_cast<float>(json["nx"].d()), 0.0f, 1.0f);
                float ny = std::clamp(static_cast<float>(json["ny"].d()), 0.0f, 1.0f);
                bool isSecret = json.has("secret") ? json["secret"].b() : false;

                Sprite sp;
                sp.uid = getQuadrant(nx, ny);
                sp.ownerId = sender->id;
                sp.visibleTo = isSecret ? sender->id : -1;
                sprites.push_back(sp);

                sender->money += isSecret ? 25 : 10;

                SoundEvent snd;
                snd.pitch = 0.75f + (1.0f - ny) * 0.5f;
                snd.audibleTo = isSecret ? sender->id : -1;
                pendingSounds.push_back(snd);*/
                std::cout << "A Player has Clicked\n";
            }
            else if (type == "resign") {
                if(sender->id!=currentTurn) return;
                in_game[sender->id]=false;
                communicate("FOLD!",sender->name);
                moveTurn();
                //removePlayerPermanently(resigningId, "You resigned from the game.");
                return; // sender pointer is now invalid after erase!
            }
            // --- HOST RESETS TO LOBBY ---
            else if (type == "reset_lobby" && currentPhase == GamePhase::GAME_OVER && sender->isHost) {
                sprites.clear();
                pendingSounds.clear();
                // Clean out any players who never reconnected before resetting
                players.erase(
                    std::remove_if(players.begin(), players.end(), [](const Player& p) { return p.conn == nullptr; }),
                    players.end()
                );
                //for (auto& p : players) p.score = 0;
                assignHostIfNeeded();

                currentPhase = GamePhase::LOBBY;
                broadcastPhaseState();
            }
        });

    app.validate();
    app.port(9005).multithreaded().run();

    serverRunning = false;
    loopThread.join();
}
