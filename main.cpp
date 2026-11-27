#include <SFML/Audio.hpp>
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <list>
#include <map>
#include <string>
#include <vector>

// ------------------------------------------------------------
// BLOCK BUSTER - SFML 3
// Visual direction: Subway Edition
// Bright sky, graffiti wall, railway tracks, painted train cars
// as bricks, spinning gold coins, golden keys and a hoverboard.
// ------------------------------------------------------------

constexpr unsigned WINDOW_WIDTH = 600;
constexpr unsigned WINDOW_HEIGHT = 700;
constexpr float WF = 600.f;
constexpr float HF = 700.f;
constexpr int ROWS = 8;
constexpr int COLS = 10;
constexpr float BRICK_W = 60.f;
constexpr float BRICK_H = 25.f;
constexpr float BASE_PADDLE_W = 100.f;
constexpr float WIDE_PADDLE_W = 145.f;
constexpr float PADDLE_H = 14.f;
constexpr float BALL_RADIUS = 6.f;
constexpr float HORIZON = 480.f;

enum class GameState { Menu, Playing, Paused, GameOver, YouWin };
enum class PowerType { Magnet, SlowTime, Hoverboard, Key };

struct Brick {
    int hits = 0;
};

struct PowerDrop {
    float x = 0.f;
    float y = 0.f;
    PowerType type = PowerType::Magnet;
};

struct Game {
    Brick bricks[ROWS][COLS]{};
    std::vector<PowerDrop> drops;

    float paddleX = 250.f;
    float ballX = 300.f;
    float ballY = 638.f;
    float ballVX = 0.f;
    float ballVY = 0.f;
    float paddleSpeed = 420.f;

    float magnetTimer = 0.f;   // wide hoverboard
    float slowTimer = 0.f;
    bool hoverReady = false;   // hoverboard save

    int coins = 0;
    int lives = 3;             // keys
    bool launched = false;
    GameState state = GameState::Menu;
    bool hasSave = false;
};

float gTime = 0.f;

// ------------------------------------------------------------
// AUDIO (all files optional - missing files are simply skipped)
// Put them in  assets/audio/  next to the executable's working dir.
// ------------------------------------------------------------
struct Audio {
    sf::Music music;
    bool musicLoaded = false;
    std::map<std::string, sf::SoundBuffer> buffers;
    std::list<sf::Sound> voices;

    void load() {
        const char* musicExts[] = {".ogg", ".mp3", ".wav", ".flac"};
        for (const char* ext : musicExts) {
            if (music.openFromFile(std::string("assets/audio/music") + ext)) {
                music.setLooping(true);
                music.setVolume(45.f);
                musicLoaded = true;
                break;
            }
        }

        const char* names[] = {"coin", "brick_hit", "paddle", "powerup", "key",
                               "life_lost", "game_over", "win", "menu_select"};
        const char* sfxExts[] = {".wav", ".ogg", ".mp3", ".flac"};
        for (const char* name : names) {
            for (const char* ext : sfxExts) {
                sf::SoundBuffer buf;
                if (buf.loadFromFile(std::string("assets/audio/") + name + ext)) {
                    buffers.emplace(name, std::move(buf));
                    break;
                }
            }
        }
    }

    void play(const std::string& name, float volume = 80.f, float pitch = 1.f) {
        auto it = buffers.find(name);
        if (it == buffers.end()) return;
        voices.remove_if([](const sf::Sound& v) {
            return v.getStatus() == sf::SoundSource::Status::Stopped;
        });
        voices.emplace_back(it->second);
        voices.back().setVolume(volume);
        voices.back().setPitch(pitch);
        voices.back().play();
    }

    void updateMusic(bool shouldPlay) {
        if (!musicLoaded) return;
        const auto status = music.getStatus();
        if (shouldPlay && status != sf::SoundSource::Status::Playing) music.play();
        if (!shouldPlay && status == sf::SoundSource::Status::Playing) music.pause();
    }
};

Audio* gAudio = nullptr;

void sfx(const std::string& name, float volume = 80.f, float pitch = 1.f) {
    if (gAudio) gAudio->play(name, volume, pitch);
}

// Palette: saturated, sticker-bright, dark navy outlines.
const sf::Color navy(28, 36, 72);
const sf::Color snow(255, 255, 255);
const sf::Color skyTop(58, 150, 232);
const sf::Color skyBottom(176, 225, 250);
const sf::Color yellowSS(255, 206, 40);
const sf::Color orangeSS(255, 140, 30);
const sf::Color redSS(232, 62, 52);
const sf::Color blueSS(48, 122, 232);
const sf::Color greenSS(62, 188, 92);
const sf::Color pinkSS(255, 70, 150);
const sf::Color cyanSS(40, 204, 232);
const sf::Color purpleSS(140, 92, 222);
const sf::Color coinGold(255, 200, 30);
const sf::Color coinEdge(190, 118, 10);
const sf::Color keyBlue(52, 140, 255);

float paddleWidth(const Game& game) {
    return game.magnetTimer > 0.f ? WIDE_PADDLE_W : BASE_PADDLE_W;
}

sf::Color brickColor(int hits) {
    if (hits == 1) return greenSS;
    if (hits == 2) return yellowSS;
    return redSS;
}

sf::Color shade(sf::Color c, float f) {
    return sf::Color(static_cast<std::uint8_t>(std::min(255.f, c.r * f)),
                     static_cast<std::uint8_t>(std::min(255.f, c.g * f)),
                     static_cast<std::uint8_t>(std::min(255.f, c.b * f)), c.a);
}

sf::Color lerpColor(sf::Color a, sf::Color b, float t) {
    auto mix = [&](std::uint8_t x, std::uint8_t y) {
        return static_cast<std::uint8_t>(x + (y - x) * t);
    };
    return sf::Color(mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b));
}

// ------------------------------------------------------------
// GAME LOGIC
// ------------------------------------------------------------

void loadLevel(Game& game) {
    std::ifstream file("level.txt");
    int rows = 0, cols = 0;

    if (file && file >> rows >> cols && rows == ROWS && cols == COLS) {
        for (int r = 0; r < ROWS; ++r) {
            for (int c = 0; c < COLS; ++c) {
                int value = 0;
                if (file >> value) game.bricks[r][c].hits = std::clamp(value, 0, 3);
            }
        }
    } else {
        for (int r = 0; r < ROWS; ++r)
            for (int c = 0; c < COLS; ++c)
                game.bricks[r][c].hits = (r < 2 ? 3 : (r < 5 ? 2 : 1));
    }
}

void resetBallAndPaddle(Game& game) {
    game.paddleX = (WINDOW_WIDTH - paddleWidth(game)) / 2.f;
    game.ballX = game.paddleX + paddleWidth(game) / 2.f;
    game.ballY = 638.f;
    game.ballVX = 0.f;
    game.ballVY = 0.f;
    game.launched = false;
}

void newGame(Game& game) {
    game.coins = 0;
    game.lives = 3;
    game.magnetTimer = 0.f;
    game.slowTimer = 0.f;
    game.hoverReady = false;
    game.drops.clear();
    loadLevel(game);
    resetBallAndPaddle(game);
    game.state = GameState::Playing;
}

void saveGame(const Game& game) {
    std::ofstream file("savegame.txt");
    if (!file) return;

    file << "SURF1\n";
    file << game.coins << ' ' << game.lives << ' ' << game.paddleX << '\n';
    file << game.ballX << ' ' << game.ballY << ' ' << game.ballVX << ' '
         << game.ballVY << ' ' << game.launched << '\n';
    file << game.magnetTimer << ' ' << game.slowTimer << ' ' << game.hoverReady << '\n';

    for (int r = 0; r < ROWS; ++r) {
        for (int c = 0; c < COLS; ++c) file << game.bricks[r][c].hits << ' ';
        file << '\n';
    }

    file << game.drops.size() << '\n';
    for (const auto& drop : game.drops)
        file << drop.x << ' ' << drop.y << ' ' << static_cast<int>(drop.type) << '\n';
}

bool continueGame(Game& game) {
    std::ifstream file("savegame.txt");
    if (!file) return false;

    std::string firstToken;
    if (!(file >> firstToken)) return false;

    // SURF1 = this version, SUNROOM2 = previous theme (same layout).
    const bool modernSave = (firstToken == "SURF1" || firstToken == "SUNROOM2");
    if (modernSave) {
        if (!(file >> game.coins >> game.lives >> game.paddleX)) return false;
    } else {
        // Read saves made by the original version, where the first token was score.
        try {
            game.coins = std::stoi(firstToken);
        } catch (...) {
            return false;
        }
        if (!(file >> game.lives >> game.paddleX)) return false;
    }

    if (!(file >> game.ballX >> game.ballY >> game.ballVX >> game.ballVY >> game.launched))
        return false;

    game.magnetTimer = 0.f;
    game.slowTimer = 0.f;
    game.hoverReady = false;
    if (modernSave) {
        if (!(file >> game.magnetTimer >> game.slowTimer >> game.hoverReady)) return false;
    }

    for (int r = 0; r < ROWS; ++r)
        for (int c = 0; c < COLS; ++c)
            if (!(file >> game.bricks[r][c].hits)) return false;

    game.drops.clear();
    if (modernSave) {
        std::size_t dropCount = 0;
        if (file >> dropCount) {
            for (std::size_t i = 0; i < dropCount; ++i) {
                PowerDrop drop;
                int type = 0;
                if (file >> drop.x >> drop.y >> type) {
                    drop.type = static_cast<PowerType>(std::clamp(type, 0, 3));
                    game.drops.push_back(drop);
                }
            }
        }
    }

    game.state = GameState::Playing;
    return true;
}

void clearSave() {
    std::ofstream("savegame.txt", std::ios::trunc);
}

int remainingBricks(const Game& game) {
    int count = 0;
    for (const auto& row : game.bricks)
        for (const auto& brick : row)
            if (brick.hits > 0) ++count;
    return count;
}

void launchBall(Game& game) {
    if (game.launched) return;
    game.launched = true;
    game.ballVX = (std::rand() % 2 == 0 ? -190.f : 190.f);
    game.ballVY = -300.f;
}

void activatePower(Game& game, PowerType type) {
    switch (type) {
        case PowerType::Magnet:
            game.magnetTimer = 10.f;
            sfx("powerup");
            break;
        case PowerType::SlowTime:
            game.slowTimer = 7.f;
            sfx("powerup");
            break;
        case PowerType::Hoverboard:
            game.hoverReady = true;
            sfx("powerup");
            break;
        case PowerType::Key:
            ++game.lives;  // collecting a key = +1 life
            sfx("key");
            break;
    }
}

void updateGame(Game& game, float dt) {
    game.magnetTimer = std::max(0.f, game.magnetTimer - dt);
    game.slowTimer = std::max(0.f, game.slowTimer - dt);

    const float currentPaddleW = paddleWidth(game);

    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Left) ||
        sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A))
        game.paddleX -= game.paddleSpeed * dt;

    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Right) ||
        sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D))
        game.paddleX += game.paddleSpeed * dt;

    game.paddleX = std::clamp(game.paddleX, 0.f, WINDOW_WIDTH - currentPaddleW);

    // Falling pickups drop from destroyed train cars.
    const sf::FloatRect paddleCatch({game.paddleX, 650.f}, {currentPaddleW, PADDLE_H});
    for (auto it = game.drops.begin(); it != game.drops.end();) {
        it->y += 155.f * dt;
        const sf::FloatRect dropBounds({it->x - 11.f, it->y - 11.f}, {22.f, 22.f});

        if (dropBounds.findIntersection(paddleCatch)) {
            activatePower(game, it->type);
            it = game.drops.erase(it);
        } else if (it->y > WINDOW_HEIGHT + 20.f) {
            it = game.drops.erase(it);
        } else {
            ++it;
        }
    }

    if (!game.launched) {
        game.ballX = game.paddleX + currentPaddleW / 2.f;
        game.ballY = 638.f;
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Space)) launchBall(game);
        return;
    }

    const float timeScale = game.slowTimer > 0.f ? 0.68f : 1.f;
    game.ballX += game.ballVX * dt * timeScale;
    game.ballY += game.ballVY * dt * timeScale;

    if (game.ballX - BALL_RADIUS <= 0.f) {
        game.ballX = BALL_RADIUS;
        game.ballVX = std::abs(game.ballVX);
    }
    if (game.ballX + BALL_RADIUS >= WINDOW_WIDTH) {
        game.ballX = WINDOW_WIDTH - BALL_RADIUS;
        game.ballVX = -std::abs(game.ballVX);
    }
    if (game.ballY - BALL_RADIUS <= 50.f) {
        game.ballY = 50.f + BALL_RADIUS;
        game.ballVY = std::abs(game.ballVY);
    }

    const sf::FloatRect ballBounds({game.ballX - BALL_RADIUS, game.ballY - BALL_RADIUS},
                                   {BALL_RADIUS * 2.f, BALL_RADIUS * 2.f});

    if (game.ballVY > 0.f) {
        const sf::FloatRect paddleBounds({game.paddleX, 650.f}, {currentPaddleW, PADDLE_H});
        if (ballBounds.findIntersection(paddleBounds)) {
            game.ballY = 650.f - BALL_RADIUS;
            const float offset = (game.ballX - (game.paddleX + currentPaddleW / 2.f)) /
                                 (currentPaddleW / 2.f);
            game.ballVX = offset * 260.f;
            game.ballVY = -std::max(230.f, std::abs(game.ballVY));
            sfx("paddle", 60.f);
        }
    }

    bool hitBrick = false;
    for (int r = 0; r < ROWS && !hitBrick; ++r) {
        for (int c = 0; c < COLS && !hitBrick; ++c) {
            Brick& brick = game.bricks[r][c];
            if (brick.hits <= 0) continue;

            const sf::FloatRect brickBounds(
                {c * BRICK_W + 2.f, 100.f + r * BRICK_H + 2.f},
                {BRICK_W - 4.f, BRICK_H - 4.f});

            if (auto overlap = ballBounds.findIntersection(brickBounds)) {
                --brick.hits;
                game.coins += brick.hits == 0 ? 50 : 10;
                if (brick.hits == 0) sfx("coin", 80.f, 0.95f + (std::rand() % 15) / 100.f);
                else sfx("brick_hit", 70.f);

                if (brick.hits == 0 && std::rand() % 100 < 16) {
                    const int roll = std::rand() % 100;
                    PowerType type = PowerType::Key;               // 20%
                    if (roll < 30) type = PowerType::Magnet;       // 30%
                    else if (roll < 55) type = PowerType::SlowTime; // 25%
                    else if (roll < 80) type = PowerType::Hoverboard; // 25%

                    game.drops.push_back({
                        c * BRICK_W + BRICK_W / 2.f,
                        100.f + r * BRICK_H + BRICK_H / 2.f,
                        type
                    });
                }

                if (overlap->size.x < overlap->size.y)
                    game.ballVX = -game.ballVX;
                else
                    game.ballVY = -game.ballVY;

                hitBrick = true;
            }
        }
    }

    if (game.ballY - BALL_RADIUS > WINDOW_HEIGHT) {
        if (game.hoverReady) {
            game.hoverReady = false;
            sfx("powerup");
            resetBallAndPaddle(game);
        } else {
            --game.lives;
            if (game.lives <= 0) {
                game.state = GameState::GameOver;
                sfx("game_over");
                clearSave();
            } else {
                sfx("life_lost");
                resetBallAndPaddle(game);
            }
        }
    }

    if (remainingBricks(game) == 0) {
        game.state = GameState::YouWin;
        sfx("win");
        clearSave();
    }
}

// ------------------------------------------------------------
// DRAWING HELPERS
// ------------------------------------------------------------

// Centered, outlined "sticker" text, optionally rotated (for graffiti tags).
void drawStyled(sf::RenderWindow& window, const sf::Font& font, const std::string& value,
                unsigned size, sf::Vector2f center, sf::Color fill = snow,
                sf::Color outline = navy, float thick = 2.f, float rotation = 0.f) {
    sf::Text text(font, value, size);
    const auto b = text.getLocalBounds();
    text.setOrigin({b.position.x + b.size.x / 2.f, b.position.y + b.size.y / 2.f});
    text.setPosition(center);
    text.setRotation(sf::degrees(rotation));
    text.setFillColor(fill);
    text.setOutlineColor(outline);
    text.setOutlineThickness(thick);
    window.draw(text);
}

void drawTextLeft(sf::RenderWindow& window, const sf::Font& font, const std::string& value,
                  unsigned size, sf::Vector2f position, sf::Color fill = snow,
                  sf::Color outline = navy, float thick = 2.f) {
    sf::Text text(font, value, size);
    text.setPosition(position);
    text.setFillColor(fill);
    text.setOutlineColor(outline);
    text.setOutlineThickness(thick);
    window.draw(text);
}

void drawCenteredText(sf::RenderWindow& window, const sf::Font& font, const std::string& value,
                      unsigned size, float y, sf::Color fill = snow,
                      sf::Color outline = navy, float thick = 2.f) {
    drawStyled(window, font, value, size, {WF / 2.f, y}, fill, outline, thick);
}

void drawPill(sf::RenderWindow& window, sf::Vector2f pos, sf::Vector2f size, sf::Color fill) {
    const float r = size.y / 2.f;
    sf::RectangleShape body({std::max(0.f, size.x - size.y), size.y});
    body.setPosition({pos.x + r, pos.y});
    body.setFillColor(fill);
    window.draw(body);

    sf::CircleShape cap(r, 24);
    cap.setFillColor(fill);
    cap.setPosition(pos);
    window.draw(cap);
    cap.setPosition({pos.x + size.x - size.y, pos.y});
    window.draw(cap);
}

void drawPillOutlined(sf::RenderWindow& window, sf::Vector2f pos, sf::Vector2f size,
                      sf::Color fill, sf::Color border, float bw) {
    drawPill(window, {pos.x - bw, pos.y - bw}, {size.x + bw * 2.f, size.y + bw * 2.f}, border);
    drawPill(window, pos, size, fill);
}

// Yellow/black hazard stripes (like track-side barriers).
void drawHazard(sf::RenderWindow& window, float x, float y, float w, float h) {
    sf::RectangleShape base({w, h});
    base.setPosition({x, y});
    base.setFillColor(navy);
    window.draw(base);

    for (float sx = x - h; sx < x + w; sx += h * 2.f) {
        sf::ConvexShape stripe(4);
        stripe.setPoint(0, {std::clamp(sx, x, x + w), y + h});
        stripe.setPoint(1, {std::clamp(sx + h, x, x + w), y});
        stripe.setPoint(2, {std::clamp(sx + h * 2.f, x, x + w), y});
        stripe.setPoint(3, {std::clamp(sx + h, x, x + w), y + h});
        stripe.setFillColor(yellowSS);
        window.draw(stripe);
    }
}

// Spinning gold coin. spin < 0 draws it flat (no spin).
void drawCoin(sf::RenderWindow& window, sf::Vector2f pos, float r, float spin) {
    const float sx = spin < 0.f ? 1.f : std::max(0.15f, std::abs(std::cos(spin)));

    sf::CircleShape outer(r, 40);
    outer.setOrigin({r, r});
    outer.setScale({sx, 1.f});
    outer.setPosition(pos);
    outer.setFillColor(coinGold);
    outer.setOutlineThickness(std::max(1.5f, r * 0.14f));
    outer.setOutlineColor(coinEdge);
    window.draw(outer);

    const float ri = r * 0.62f;
    sf::CircleShape inner(ri, 40);
    inner.setOrigin({ri, ri});
    inner.setScale({sx, 1.f});
    inner.setPosition(pos);
    inner.setFillColor(sf::Color(255, 228, 100));
    inner.setOutlineThickness(std::max(1.f, r * 0.08f));
    inner.setOutlineColor(coinEdge);
    window.draw(inner);

    const float rh = r * 0.14f;
    sf::CircleShape shine(rh, 12);
    shine.setOrigin({rh, rh});
    shine.setPosition({pos.x - r * 0.3f * sx, pos.y - r * 0.32f});
    shine.setFillColor(sf::Color(255, 255, 255, 210));
    window.draw(shine);
}

// Golden key, L = total length.
void drawKey(sf::RenderWindow& window, sf::Vector2f c, float L, sf::Color fill = keyBlue, sf::Color outline = navy) {
    const float ol = std::max(1.2f, L * 0.04f);
    auto rect = [&](float x, float y, float w, float h) {
        sf::RectangleShape r({w, h});
        r.setPosition({x, y});
        r.setFillColor(fill);
        r.setOutlineThickness(ol);
        r.setOutlineColor(outline);
        window.draw(r);
    };

    const float shaftH = L * 0.13f;
    const float headR = L * 0.2f;
    const float headX = c.x - L * 0.3f;
    const float shaftEnd = c.x + L * 0.5f;

    rect(shaftEnd - L * 0.12f, c.y, L * 0.09f, L * 0.2f);  // teeth
    rect(shaftEnd - L * 0.30f, c.y, L * 0.09f, L * 0.14f);
    rect(headX, c.y - shaftH / 2.f, shaftEnd - headX, shaftH);  // shaft

    sf::CircleShape head(headR, 28);
    head.setOrigin({headR, headR});
    head.setPosition({headX, c.y});
    head.setFillColor(fill);
    head.setOutlineThickness(ol);
    head.setOutlineColor(outline);
    window.draw(head);

    const float holeR = headR * 0.45f;
    sf::CircleShape hole(holeR, 20);
    hole.setOrigin({holeR, holeR});
    hole.setPosition({headX, c.y});
    hole.setFillColor(navy);
    window.draw(hole);
}

// A painted subway train car: body, darker roof, windows, white stripe.
void drawTrainCar(sf::RenderWindow& window, sf::Vector2f pos, sf::Vector2f size,
                  sf::Color base, int pips) {
    sf::RectangleShape shadow(size);
    shadow.setPosition({pos.x + 1.f, pos.y + 3.f});
    shadow.setFillColor(sf::Color(20, 30, 60, 70));
    window.draw(shadow);

    sf::RectangleShape body(size);
    body.setPosition(pos);
    body.setFillColor(base);
    body.setOutlineThickness(2.f);
    body.setOutlineColor(navy);
    window.draw(body);

    const float roofH = size.y * 0.22f;
    sf::RectangleShape roof({size.x, roofH});
    roof.setPosition(pos);
    roof.setFillColor(shade(base, 0.68f));
    window.draw(roof);

    const int n = std::max(2, static_cast<int>(size.x / 18.f));
    const float spacing = (size.x - 8.f) / n;
    const float ww = spacing * 0.62f;
    const float wh = size.y * 0.30f;
    for (int i = 0; i < n; ++i) {
        sf::RectangleShape win({ww, wh});
        win.setPosition({pos.x + 4.f + i * spacing + (spacing - ww) / 2.f, pos.y + size.y * 0.40f});
        win.setFillColor(sf::Color(175, 228, 255));
        win.setOutlineThickness(1.f);
        win.setOutlineColor(navy);
        window.draw(win);
    }

    sf::RectangleShape stripe({size.x, std::max(1.5f, size.y * 0.09f)});
    stripe.setPosition({pos.x, pos.y + size.y - size.y * 0.17f});
    stripe.setFillColor(sf::Color(255, 255, 255, 200));
    window.draw(stripe);

    for (int p = 0; p < pips; ++p) {
        sf::CircleShape dot(1.2f);
        dot.setFillColor(snow);
        dot.setPosition({pos.x + size.x / 2.f - (pips * 3.5f) / 2.f + p * 3.5f + 0.5f,
                         pos.y + roofH / 2.f - 1.f});
        window.draw(dot);
    }
}

void drawCloud(sf::RenderWindow& window, float x, float y, float s) {
    const sf::Color c(255, 255, 255, 215);
    const float rs[3] = {13.f * s, 18.f * s, 12.f * s};
    const float dx[3] = {-18.f * s, 0.f, 20.f * s};
    const float dy[3] = {4.f * s, -4.f * s, 5.f * s};
    for (int i = 0; i < 3; ++i) {
        sf::CircleShape puff(rs[i], 24);
        puff.setOrigin({rs[i], rs[i]});
        puff.setPosition({x + dx[i], y + dy[i]});
        puff.setFillColor(c);
        window.draw(puff);
    }
}

// ------------------------------------------------------------
// Background characters (original designs): a hoodie-and-beanie
// graffiti kid and a hi-vis transit officer, both mid-run.
// ------------------------------------------------------------
struct Outfit {
    sf::Color skin, top, pants, shoes, hat, accent, held;
    float bodyW;
    bool officer;
};

void drawPerson(sf::RenderWindow& window, sf::Vector2f feet, float s, float dir,
                float phase, const Outfit& o) {
    const float ol = 1.3f;
    const float bob = -std::abs(std::sin(phase)) * 3.f * s;
    const float baseY = feet.y + bob;
    const float swing = 38.f * std::sin(phase);

    sf::CircleShape shadow(14.f * s, 20);
    shadow.setOrigin({14.f * s, 14.f * s});
    shadow.setScale({1.f, 0.25f});
    shadow.setPosition(feet);
    shadow.setFillColor(sf::Color(20, 30, 60, 70));
    window.draw(shadow);

    auto box = [&](float lx, float ly, float w, float h, sf::Color c) {
        sf::RectangleShape r({w * s, h * s});
        const float px = dir > 0.f ? feet.x + lx * s : feet.x - (lx + w) * s;
        r.setPosition({px, baseY + ly * s});
        r.setFillColor(c);
        r.setOutlineThickness(ol);
        r.setOutlineColor(navy);
        window.draw(r);
    };
    auto disc = [&](float lx, float ly, float rad, sf::Color c) {
        sf::CircleShape d(rad * s, 20);
        d.setOrigin({rad * s, rad * s});
        d.setPosition({feet.x + dir * lx * s, baseY + ly * s});
        d.setFillColor(c);
        d.setOutlineThickness(ol);
        d.setOutlineColor(navy);
        window.draw(d);
    };
    // Rotating limb hinged at (hx, hy); returns the far end in screen coords.
    auto limb = [&](float hx, float hy, float len, float wid, float angle, sf::Color c) {
        sf::RectangleShape r({wid * s, len * s});
        r.setOrigin({wid * s / 2.f, 0.f});
        const sf::Vector2f hip(feet.x + dir * hx * s, baseY + hy * s);
        r.setPosition(hip);
        r.setRotation(sf::degrees(angle * dir));
        r.setFillColor(c);
        r.setOutlineThickness(ol);
        r.setOutlineColor(navy);
        window.draw(r);
        const float rad = angle * dir * 3.14159f / 180.f;
        return sf::Vector2f(hip.x - std::sin(rad) * len * s, hip.y + std::cos(rad) * len * s);
    };
    auto shoe = [&](sf::Vector2f end) {
        sf::CircleShape sh(4.5f * s, 16);
        sh.setOrigin({4.5f * s, 4.5f * s});
        sh.setScale({1.5f, 0.9f});
        sh.setPosition({end.x + dir * 3.f * s, end.y - 1.f * s});
        sh.setFillColor(o.shoes);
        sh.setOutlineThickness(ol);
        sh.setOutlineColor(navy);
        window.draw(sh);
    };

    // Back leg + back arm
    shoe(limb(0.f, -22.f, 22.f, 7.f, swing, shade(o.pants, 0.85f)));
    if (!o.officer) box(-o.bodyW / 2.f - 5.f, -44.f, 6.f, 16.f, o.accent);  // backpack
    limb(0.f, -43.f, 16.f, 6.f, swing * 0.9f, shade(o.top, 0.85f));

    // Torso
    box(-o.bodyW / 2.f, -46.f, o.bodyW, 25.f, o.top);
    if (o.officer) {
        box(-o.bodyW / 2.f, -46.f, 5.f, 25.f, o.accent);
        box(o.bodyW / 2.f - 5.f, -46.f, 5.f, 25.f, o.accent);
        box(-o.bodyW / 2.f, -36.f, o.bodyW, 3.f, snow);
    } else {
        box(-5.f, -32.f, 10.f, 6.f, shade(o.top, 0.8f));  // hoodie pocket
    }

    // Front leg
    shoe(limb(0.f, -22.f, 22.f, 7.f, -swing, o.pants));

    // Head, face, headgear
    disc(0.f, -55.f, 9.f, o.skin);
    disc(4.f, -56.f, 1.2f, navy);
    if (o.officer) {
        disc(7.f, -51.f, 1.8f, snow);              // whistle
        box(-10.f, -65.f, 20.f, 7.f, o.hat);       // peaked cap
        box(2.f, -59.f, 12.f, 3.f, shade(o.hat, 0.7f));
        disc(-3.f, -62.f, 1.6f, yellowSS);
    } else {
        box(-9.5f, -65.f, 19.f, 8.f, o.hat);       // beanie
        disc(0.f, -67.f, 3.f, o.accent);
    }

    // Front arm holding a spray can / flashlight
    const sf::Vector2f hand = limb(0.f, -43.f, 16.f, 6.f, -swing * 0.9f, o.top);
    sf::CircleShape fist(3.f * s, 14);
    fist.setOrigin({3.f * s, 3.f * s});
    fist.setPosition(hand);
    fist.setFillColor(o.skin);
    fist.setOutlineThickness(ol);
    fist.setOutlineColor(navy);
    window.draw(fist);

    sf::RectangleShape item({5.f * s, 10.f * s});
    item.setPosition({hand.x - 2.5f * s + dir * 3.f * s, hand.y - 9.f * s});
    item.setFillColor(o.held);
    item.setOutlineThickness(ol);
    item.setOutlineColor(navy);
    window.draw(item);
}

void drawBackground(sf::RenderWindow& window, const sf::Font& font) {
    window.clear(skyBottom);

    // Sky gradient.
    const int bands = 24;
    const float bandH = HORIZON / bands;
    for (int i = 0; i < bands; ++i) {
        sf::RectangleShape band({WF, bandH + 1.f});
        band.setPosition({0.f, i * bandH});
        band.setFillColor(lerpColor(skyTop, skyBottom, static_cast<float>(i) / (bands - 1)));
        window.draw(band);
    }

    drawCloud(window, 130.f, 78.f, 1.2f);
    drawCloud(window, 440.f, 72.f, 1.0f);
    drawCloud(window, 300.f, 330.f, 0.9f);

    // City skyline.
    for (int i = 0; i < 12; ++i) {
        const float w = 46.f + static_cast<float>((i * 7) % 16);
        const float h = 70.f + static_cast<float>((i * 37) % 95);
        const float x = i * 52.f - 8.f;
        sf::RectangleShape b({w, h});
        b.setPosition({x, 385.f - h});
        b.setFillColor(sf::Color(108, 156, 212));
        window.draw(b);

        for (float wy = 385.f - h + 10.f; wy < 372.f; wy += 20.f) {
            for (float wx = x + 7.f; wx < x + w - 8.f; wx += 14.f) {
                sf::RectangleShape win({6.f, 8.f});
                win.setPosition({wx, wy});
                win.setFillColor(sf::Color(210, 235, 252, 150));
                window.draw(win);
            }
        }
    }

    // Concrete graffiti wall.
    sf::RectangleShape wall({WF, 85.f});
    wall.setPosition({0.f, 385.f});
    wall.setFillColor(sf::Color(154, 160, 178));
    window.draw(wall);

    sf::RectangleShape cap({WF, 6.f});
    cap.setPosition({0.f, 385.f});
    cap.setFillColor(sf::Color(196, 200, 214));
    window.draw(cap);

    for (float y = 402.f; y < 470.f; y += 24.f) {
        sf::RectangleShape line({WF, 2.f});
        line.setPosition({0.f, y});
        line.setFillColor(sf::Color(60, 66, 90, 45));
        window.draw(line);
    }
    for (float x = 100.f; x < WF; x += 100.f) {
        sf::RectangleShape joint({2.f, 85.f});
        joint.setPosition({x, 385.f});
        joint.setFillColor(sf::Color(60, 66, 90, 45));
        window.draw(joint);
    }

    // Spray splotches and tags.
    const struct { float x, y, r; sf::Color c; } splashes[] = {
        {60.f, 420.f, 18.f, sf::Color(255, 70, 150, 150)},
        {255.f, 410.f, 22.f, sf::Color(40, 204, 232, 140)},
        {470.f, 425.f, 18.f, sf::Color(255, 206, 40, 150)},
        {570.f, 405.f, 14.f, sf::Color(62, 188, 92, 140)},
    };
    for (const auto& s : splashes) {
        sf::CircleShape dot(s.r, 24);
        dot.setOrigin({s.r, s.r});
        dot.setPosition({s.x, s.y});
        dot.setFillColor(s.c);
        window.draw(dot);
    }
    drawStyled(window, font, "ISNT IT", 44, {150.f, 414.f}, pinkSS, navy, 3.f, -6.f);
    drawStyled(window, font, "AMAZING", 40, {400.f, 412.f}, yellowSS, navy, 3.f, 4.f);

    // Distant train passing on the far track.
    const sf::Color carColors[4] = {blueSS, yellowSS, redSS, greenSS};
    for (int i = -1; i < 6; ++i)
        drawTrainCar(window, {i * 118.f - 30.f, 436.f}, {110.f, 34.f}, carColors[(i + 1) % 4], 0);

    drawHazard(window, 0.f, 470.f, WF, 10.f);

    // Gravel ground.
    sf::RectangleShape ground({WF, HF - HORIZON});
    ground.setPosition({0.f, HORIZON});
    ground.setFillColor(sf::Color(172, 130, 94));
    window.draw(ground);

    for (int i = 0; i < 70; ++i) {
        const float x = static_cast<float>((i * 97 + 13) % WINDOW_WIDTH);
        const float y = HORIZON + static_cast<float>((i * 53) % 220);
        sf::CircleShape pebble((i % 3 == 0) ? 2.f : 1.3f);
        pebble.setPosition({x, y});
        pebble.setFillColor(sf::Color(118, 84, 58, 120));
        window.draw(pebble);
    }

    // Three railway tracks converging to the horizon.
    const float vx = WF / 2.f;
    const float span = HF - HORIZON;
    const float trackX[3] = {100.f, 300.f, 500.f};
    for (float xb : trackX) {
        for (int i = 1; i <= 16; ++i) {
            const float t = std::pow(static_cast<float>(i) / 16.f, 1.7f);
            const float cx = vx + (xb - vx) * t;
            const float half = 58.f * t;
            sf::RectangleShape sleeper({half * 2.f, 2.f + 7.f * t});
            sleeper.setOrigin({half, 0.f});
            sleeper.setPosition({cx, HORIZON + span * t});
            sleeper.setFillColor(sf::Color(122, 84, 58));
            window.draw(sleeper);
        }
        for (int side = -1; side <= 1; side += 2) {
            sf::ConvexShape rail(4);
            const float bx = xb + side * 40.f;
            rail.setPoint(0, {vx - 0.5f, HORIZON});
            rail.setPoint(1, {vx + 0.5f, HORIZON});
            rail.setPoint(2, {bx + 2.5f, HF});
            rail.setPoint(3, {bx - 2.5f, HF});
            rail.setFillColor(sf::Color(205, 210, 222));
            rail.setOutlineThickness(1.f);
            rail.setOutlineColor(sf::Color(90, 96, 112));
            window.draw(rail);
        }
    }

    // Background characters, running along the trackside gravel.
    const Outfit runner{sf::Color(222, 172, 130), sf::Color(150, 90, 210), sf::Color(60, 80, 150),
                        sf::Color(245, 245, 250), sf::Color(40, 190, 180), orangeSS,
                        pinkSS, 17.f, false};
    const Outfit officer{sf::Color(205, 150, 110), sf::Color(120, 140, 170), sf::Color(50, 60, 85),
                         sf::Color(40, 40, 50), sf::Color(35, 55, 110), orangeSS,
                         sf::Color(255, 224, 70), 22.f, true};
    drawPerson(window, {62.f, 548.f}, 1.15f, 1.f, gTime * 10.f, runner);
    drawPerson(window, {538.f, 552.f}, 1.25f, -1.f, gTime * 8.f + 1.f, officer);
}

void drawBricks(sf::RenderWindow& window, const Game& game) {
    for (int r = 0; r < ROWS; ++r) {
        for (int c = 0; c < COLS; ++c) {
            const int hits = game.bricks[r][c].hits;
            if (hits <= 0) continue;
            drawTrainCar(window, {c * BRICK_W + 3.f, 100.f + r * BRICK_H + 3.f},
                         {BRICK_W - 6.f, BRICK_H - 6.f}, brickColor(hits), hits);
        }
    }
}

void drawPowerDrop(sf::RenderWindow& window, const sf::Font& font, const PowerDrop& drop) {
    sf::Color colour = redSS;
    if (drop.type == PowerType::SlowTime) colour = purpleSS;
    else if (drop.type == PowerType::Hoverboard) colour = cyanSS;
    else if (drop.type == PowerType::Key) colour = sf::Color(190, 222, 255);

    const float pulse = 1.f + 0.12f * std::sin(gTime * 8.f);

    sf::CircleShape halo(16.f * pulse, 28);
    halo.setOrigin({16.f * pulse, 16.f * pulse});
    halo.setPosition({drop.x, drop.y});
    halo.setFillColor(sf::Color(colour.r, colour.g, colour.b, 80));
    window.draw(halo);

    sf::CircleShape token(11.f, 28);
    token.setOrigin({11.f, 11.f});
    token.setPosition({drop.x, drop.y});
    token.setFillColor(colour);
    token.setOutlineThickness(2.f);
    token.setOutlineColor(navy);
    window.draw(token);

    if (drop.type == PowerType::Key) {
        drawKey(window, {drop.x, drop.y - 1.f}, 17.f, keyBlue);
    } else if (drop.type == PowerType::Hoverboard) {
        drawPillOutlined(window, {drop.x - 7.f, drop.y - 3.f}, {14.f, 6.f}, orangeSS, navy, 1.f);
    } else {
        const std::string symbol = (drop.type == PowerType::Magnet) ? "M" : "S";
        drawStyled(window, font, symbol, 13, {drop.x, drop.y - 1.f}, snow, navy, 1.5f);
    }
}

void drawHUD(sf::RenderWindow& window, const sf::Font& font, const Game& game) {
    drawPillOutlined(window, {10.f, 10.f}, {580.f, 42.f}, navy, yellowSS, 3.f);

    // Coins.
    drawCoin(window, {40.f, 31.f}, 11.f, gTime * 3.f);
    drawTextLeft(window, font, std::to_string(game.coins), 20, {60.f, 16.f}, yellowSS, navy, 0.f);

    // Title.
    drawStyled(window, font, "BLOCK BUSTER", 18, {300.f, 31.f}, snow, navy, 0.f);

    // Keys (lives).
    drawKey(window, {484.f, 31.f}, 28.f, keyBlue, snow);
    drawTextLeft(window, font, "x " + std::to_string(game.lives), 20, {508.f, 16.f}, snow, navy, 0.f);

    if (game.magnetTimer > 0.f)
        drawTextLeft(window, font,
                     "MAGNET " + std::to_string(static_cast<int>(std::ceil(game.magnetTimer))) + "s",
                     13, {20.f, 672.f}, pinkSS, navy, 2.5f);
    if (game.slowTimer > 0.f)
        drawTextLeft(window, font,
                     "SLOW-MO " + std::to_string(static_cast<int>(std::ceil(game.slowTimer))) + "s",
                     13, {165.f, 672.f}, purpleSS, snow, 2.5f);
    if (game.hoverReady)
        drawTextLeft(window, font, "HOVERBOARD READY", 13, {330.f, 672.f}, cyanSS, navy, 2.5f);
}

void drawGame(sf::RenderWindow& window, const sf::Font& font, const Game& game) {
    drawBackground(window, font);
    drawHUD(window, font, game);
    drawBricks(window, game);

    for (const auto& drop : game.drops) drawPowerDrop(window, font, drop);

    const float w = paddleWidth(game);

    // Hoverboard paddle: pill deck, neon underglow, soft ground shadow.
    drawPill(window, {game.paddleX + 4.f, 670.f}, {w - 8.f, 8.f}, sf::Color(20, 30, 60, 70));

    const float glow = 0.6f + 0.4f * std::sin(gTime * 6.f);
    sf::RectangleShape underglow({w - 16.f, 4.f});
    underglow.setPosition({game.paddleX + 8.f, 665.f});
    underglow.setFillColor(sf::Color(40, 204, 232, static_cast<std::uint8_t>(110 + 100 * glow)));
    window.draw(underglow);

    drawPillOutlined(window, {game.paddleX, 650.f}, {w, PADDLE_H},
                     game.magnetTimer > 0.f ? pinkSS : orangeSS, navy, 2.f);

    sf::RectangleShape deckStripe({w - 24.f, 3.f});
    deckStripe.setPosition({game.paddleX + 12.f, 655.f});
    deckStripe.setFillColor(cyanSS);
    window.draw(deckStripe);

    // Ball: white spray-paint ball with a bright halo.
    sf::CircleShape halo(12.f);
    halo.setOrigin({12.f, 12.f});
    halo.setPosition({game.ballX, game.ballY});
    halo.setFillColor(sf::Color(255, 255, 255, 75));
    window.draw(halo);

    sf::CircleShape ball(BALL_RADIUS);
    ball.setOrigin({BALL_RADIUS, BALL_RADIUS});
    ball.setPosition({game.ballX, game.ballY});
    ball.setFillColor(snow);
    ball.setOutlineThickness(2.f);
    ball.setOutlineColor(navy);
    window.draw(ball);

    sf::CircleShape fleck(2.f);
    fleck.setOrigin({2.f, 2.f});
    fleck.setPosition({game.ballX + 1.5f, game.ballY + 1.5f});
    fleck.setFillColor(pinkSS);
    window.draw(fleck);

    // Hoverboard save: glowing neon barrier along the bottom.
    if (game.hoverReady) {
        drawPill(window, {36.f, 684.f}, {WF - 72.f, 9.f}, sf::Color(40, 204, 232, 90));
        drawPillOutlined(window, {40.f, 686.f}, {WF - 80.f, 5.f}, cyanSS, navy, 1.5f);
    }

    if (!game.launched)
        drawCenteredText(window, font, "PRESS SPACE TO SERVE", 16, 612.f, yellowSS, navy, 3.f);
}

void drawOverlay(sf::RenderWindow& window, const sf::Font& font,
                 const std::string& title, const std::string& subtitle) {
    sf::RectangleShape dim({WF, HF});
    dim.setFillColor(sf::Color(10, 16, 40, 150));
    window.draw(dim);

    sf::RectangleShape card({470.f, 170.f});
    card.setOrigin({235.f, 85.f});
    card.setPosition({WF / 2.f, 340.f});
    card.setFillColor(navy);
    card.setOutlineThickness(4.f);
    card.setOutlineColor(yellowSS);
    window.draw(card);

    drawHazard(window, 65.f, 255.f, 470.f, 10.f);

    drawStyled(window, font, title, 42, {WF / 2.f, 315.f}, yellowSS, sf::Color(10, 16, 40), 4.f);
    drawStyled(window, font, subtitle, 15, {WF / 2.f, 380.f}, snow, navy, 0.f);
}

void drawMenu(sf::RenderWindow& window, const sf::Font& font, const Game& game) {
    drawBackground(window, font);

    drawCoin(window, {78.f, 185.f}, 36.f, gTime * 3.f);
    drawKey(window, {522.f, 185.f}, 84.f, keyBlue);

    drawStyled(window, font, "BLOCK", 78, {300.f, 140.f}, yellowSS, navy, 7.f, -4.f);
    drawStyled(window, font, "BUSTER", 78, {300.f, 228.f}, pinkSS, navy, 7.f, -4.f);

    drawPillOutlined(window, {170.f, 290.f}, {260.f, 32.f}, redSS, snow, 3.f);
    drawStyled(window, font, "SUBWAY EDITION", 17, {300.f, 306.f}, snow, navy, 0.f);

    drawPillOutlined(window, {140.f, 502.f}, {320.f, 46.f}, yellowSS, navy, 3.f);
    drawStyled(window, font, "ENTER  -  PLAY", 22, {300.f, 525.f}, navy, navy, 0.f);

    drawPillOutlined(window, {150.f, 562.f}, {300.f, 40.f},
                     game.hasSave ? greenSS : sf::Color(160, 168, 185), navy, 3.f);
    drawStyled(window, font, game.hasSave ? "C  -  CONTINUE" : "C  -  NO SAVE FOUND", 17,
               {300.f, 582.f}, snow, navy, 2.f);

    drawCenteredText(window, font, "MOVE  A / D OR ARROWS     SPACE  -  SERVE", 13, 632.f);
    drawCenteredText(window, font, "ESC  -  EXIT", 16, 662.f);
}

int main() {
    std::srand(static_cast<unsigned int>(std::time(nullptr)));

    sf::RenderWindow window(sf::VideoMode({WINDOW_WIDTH, WINDOW_HEIGHT}),
                            "Block Buster - Subway Edition");
    window.setFramerateLimit(120);

    // Chunky fonts work best. Drop a rounded display font (e.g. Lilita One)
    // into assets/font.ttf for the closest street-arcade look.
    sf::Font font;
    if (!font.openFromFile("assets/font.ttf") &&
        !font.openFromFile("assets/impact.ttf") &&
        !font.openFromFile("assets/arial.ttf") &&
        !font.openFromFile("C:/Windows/Fonts/impact.ttf") &&
        !font.openFromFile("C:/Windows/Fonts/arialbd.ttf") &&
        !font.openFromFile("C:/Windows/Fonts/arial.ttf") &&
        !font.openFromFile("C:/Windows/Fonts/segoeui.ttf")) {
        sf::err() << "Could not load a font. Put font.ttf (or arial.ttf) in assets/.\n";
        return 1;
    }

    Audio audio;
    audio.load();
    gAudio = &audio;

    Game game;
    game.hasSave = static_cast<bool>(std::ifstream("savegame.txt"));

    sf::Clock clock;
    bool escapeWasDown = false;
    bool enterWasDown = false;
    bool cWasDown = false;

    while (window.isOpen()) {
        const float dt = std::min(clock.restart().asSeconds(), 0.033f);
        gTime += dt;

        while (const auto event = window.pollEvent()) {
            if (event->is<sf::Event::Closed>()) window.close();
        }

        const bool escapeDown = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Escape);
        const bool enterDown = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Enter);
        const bool cDown = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::C);

        if (game.state == GameState::Menu) {
            if (enterDown && !enterWasDown) { sfx("menu_select"); newGame(game); }
            else if (cDown && !cWasDown && game.hasSave) {
                if (!continueGame(game)) game.hasSave = false;
                else sfx("menu_select");
            } else if (escapeDown && !escapeWasDown) window.close();
        } else if (game.state == GameState::Playing) {
            if (escapeDown && !escapeWasDown) {
                saveGame(game);
                game.hasSave = true;
                game.state = GameState::Paused;
            } else {
                updateGame(game, dt);
            }
        } else if (game.state == GameState::Paused) {
            if (enterDown && !enterWasDown) game.state = GameState::Playing;
            if (escapeDown && !escapeWasDown) game.state = GameState::Menu;
        } else if (game.state == GameState::GameOver || game.state == GameState::YouWin) {
            if (enterDown && !enterWasDown) {
                game.state = GameState::Menu;
                game.hasSave = false;
            }
        }

        escapeWasDown = escapeDown;
        enterWasDown = enterDown;
        cWasDown = cDown;

        if (game.state == GameState::Menu) {
            drawMenu(window, font, game);
        } else {
            drawGame(window, font, game);

            if (game.state == GameState::Paused)
                drawOverlay(window, font, "PAUSED", "ENTER - RESUME     ESC - MENU");
            else if (game.state == GameState::GameOver)
                drawOverlay(window, font, "BUSTED!",
                            "COINS: " + std::to_string(game.coins) + "   |   ENTER - MENU");
            else if (game.state == GameState::YouWin)
                drawOverlay(window, font, "YOU ESCAPED!",
                            "COINS: " + std::to_string(game.coins) + "   |   ENTER - MENU");
        }

        audio.updateMusic(game.state != GameState::Paused);

        window.display();
    }

    return 0;
}