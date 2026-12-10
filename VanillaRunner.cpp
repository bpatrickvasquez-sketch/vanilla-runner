    #include <SFML/Graphics.hpp>
    #include <SFML/Audio.hpp>
    #include <algorithm>
    #include <array>
    #include <cmath>
    #include <cstdint>
    #include <iostream>
    #include <map>
    #include <string>
    #include <vector>

    namespace {
    const int windowWidth = 800;
    const int windowHeight = 600;
    const int maxLevel = 15;
    const int startingLives = 3;
    const int itemsPerLevel = 4;
    const float floorY = 548.0f;
    const float playerCollisionWidth = 54.0f;
    const float playerCollisionHeight = 68.0f;
    const float attackDuration = 0.32f;
    typedef std::map<std::string, sf::Texture> TextureMap;

    struct Enemy {
        sf::Sprite sprite;
        float leftLimit;
        float rightLimit;
        float speed;
        int direction;
        bool alive;
    };

    struct Pickup {
        sf::Sprite sprite;
        bool collected;
        bool grantsPotion;
    };

    struct BonusGhost {
        sf::Sprite sprite;
        float speed;
        bool alive;
    };

    struct PotionShot {
        sf::Sprite sprite;
        sf::Vector2f velocity;
        float lifetime;
    };

    struct KillEffect {
        sf::Sprite sprite;
        float lifetime;
    };

    std::vector<sf::Int16> makeBossScreamSamples(unsigned int sampleRate) {
        std::vector<sf::Int16> samples(sampleRate);
        double phase = 0.0;
        std::uint32_t noiseState = 0x4a17u;

        for (std::size_t index = 0; index < samples.size(); ++index) {
            const float time = static_cast<float>(index) / sampleRate;
            const float attack = std::min(1.0f, time / 0.045f);
            const float release = std::min(1.0f, (1.0f - time) / 0.18f);
            const float envelope = std::max(0.0f, attack * release);
            const double frequency = 330.0 + 240.0 * std::sin(time * 17.0f) - time * 150.0;
            phase += 6.283185307179586 * frequency / sampleRate;

            noiseState = noiseState * 1664525u + 1013904223u;
            const float noise = static_cast<float>((noiseState >> 16) & 0xffffu) /
                32767.5f - 1.0f;
            const float rasp = static_cast<float>(std::sin(phase) * 0.62 +
                std::sin(phase * 2.7) * 0.25 + std::sin(phase * 4.1) * 0.13);
            const float sample = std::max(-1.0f, std::min(1.0f,
                (rasp + noise * 0.16f) * envelope));
            samples[index] = static_cast<sf::Int16>(sample * 30000.0f);
        }
        return samples;
    }

    sf::Sprite makeSprite(const TextureMap& textures, const std::string& name,
                          float maxWidth, float maxHeight) {
        const sf::Texture& texture = textures.at(name);
        const sf::Vector2u size = texture.getSize();
        sf::Sprite sprite(texture);
        const float scale = std::min(maxWidth / static_cast<float>(size.x),
                                     maxHeight / static_cast<float>(size.y));
        sprite.setScale(scale, scale);
        sprite.setOrigin(size.x / 2.0f, size.y / 2.0f);
        return sprite;
    }

    sf::FloatRect hitBounds(const sf::Sprite& sprite, float insetX, float insetY) {
        const sf::FloatRect bounds = sprite.getGlobalBounds();
        return sf::FloatRect(bounds.left + bounds.width * insetX,
                             bounds.top + bounds.height * insetY,
                             bounds.width * (1.0f - 2.0f * insetX),
                             bounds.height * (1.0f - 2.0f * insetY));
    }

    sf::FloatRect playerCollisionBounds(const sf::Sprite& player) {
        const sf::Vector2f position = player.getPosition();
        return sf::FloatRect(position.x - playerCollisionWidth / 2.0f,
                             position.y - playerCollisionHeight / 2.0f,
                             playerCollisionWidth, playerCollisionHeight);
    }

    sf::FloatRect playerHitBounds(const sf::Sprite& player, float insetX, float insetY) {
        const sf::FloatRect bounds = playerCollisionBounds(player);
        return sf::FloatRect(bounds.left + bounds.width * insetX,
                             bounds.top + bounds.height * insetY,
                             bounds.width * (1.0f - 2.0f * insetX),
                             bounds.height * (1.0f - 2.0f * insetY));
    }

    bool touchesWall(const sf::Sprite& sprite,
                     const std::vector<sf::RectangleShape>& walls,
                     float insetX = 0.2f, float insetY = 0.2f) {
        const sf::FloatRect bounds = hitBounds(sprite, insetX, insetY);
        for (const sf::RectangleShape& wall : walls) {
            if (bounds.intersects(wall.getGlobalBounds())) {
                return true;
            }
        }
        return false;
    }

    sf::IntRect visibleTextureRect(const sf::Texture& texture) {
        static std::map<const sf::Texture*, sf::IntRect> cachedRects;
        const auto cachedRect = cachedRects.find(&texture);
        if (cachedRect != cachedRects.end()) {
            return cachedRect->second;
        }

        const sf::Image image = texture.copyToImage();
        const sf::Vector2u size = image.getSize();
        unsigned int left = size.x;
        unsigned int top = size.y;
        unsigned int right = 0;
        unsigned int bottom = 0;

        for (unsigned int y = 0; y < size.y; ++y) {
            for (unsigned int x = 0; x < size.x; ++x) {
                if (image.getPixel(x, y).a > 8) {
                    left = std::min(left, x);
                    top = std::min(top, y);
                    right = std::max(right, x);
                    bottom = std::max(bottom, y);
                }
            }
        }

        if (left > right || top > bottom) {
            const sf::IntRect fullRect(0, 0, static_cast<int>(size.x), static_cast<int>(size.y));
            cachedRects[&texture] = fullRect;
            return fullRect;
        }
        const sf::IntRect visibleRect(static_cast<int>(left), static_cast<int>(top),
                                      static_cast<int>(right - left + 1),
                                      static_cast<int>(bottom - top + 1));
        cachedRects[&texture] = visibleRect;
        return visibleRect;
    }

    void setFrame(sf::Sprite& sprite, const TextureMap& textures,
                  const std::string& name, bool facingRight,
                  float maxWidth, float maxHeight, bool keepHeight = false) {
        const sf::Texture& texture = textures.at(name);
        const sf::IntRect visibleRect = visibleTextureRect(texture);
        const float scale = keepHeight
            ? maxHeight / static_cast<float>(visibleRect.height)
            : std::min(maxWidth / static_cast<float>(visibleRect.width),
                       maxHeight / static_cast<float>(visibleRect.height));
        const sf::Vector2f position = sprite.getPosition();
        sprite.setTexture(texture, true);
        sprite.setTextureRect(visibleRect);
        sprite.setOrigin(visibleRect.width / 2.0f, visibleRect.height / 2.0f);
        sprite.setScale(facingRight ? scale : -scale, scale);
        sprite.setPosition(position);
    }

    std::vector<sf::FloatRect> levelPlatforms(int level) {
        std::vector<sf::FloatRect> platforms;
        platforms.push_back(sf::FloatRect(0.0f, floorY, windowWidth, 52.0f));

        switch ((level - 1) % 3) {
        case 0:
            platforms.push_back(sf::FloatRect(45.0f, 445.0f, 175.0f, 16.0f));
            platforms.push_back(sf::FloatRect(285.0f, 365.0f, 170.0f, 16.0f));
            platforms.push_back(sf::FloatRect(535.0f, 285.0f, 175.0f, 16.0f));
            platforms.push_back(sf::FloatRect(555.0f, 445.0f, 170.0f, 16.0f));
            break;
        case 1:
            platforms.push_back(sf::FloatRect(70.0f, 455.0f, 175.0f, 16.0f));
            platforms.push_back(sf::FloatRect(330.0f, 375.0f, 160.0f, 16.0f));
            platforms.push_back(sf::FloatRect(555.0f, 295.0f, 180.0f, 16.0f));
            platforms.push_back(sf::FloatRect(305.0f, 275.0f, 150.0f, 16.0f));
            break;
        default:
            platforms.push_back(sf::FloatRect(35.0f, 425.0f, 185.0f, 16.0f));
            platforms.push_back(sf::FloatRect(300.0f, 345.0f, 165.0f, 16.0f));
            platforms.push_back(sf::FloatRect(555.0f, 265.0f, 180.0f, 16.0f));
            platforms.push_back(sf::FloatRect(570.0f, 425.0f, 155.0f, 16.0f));
            break;
        }
        return platforms;
    }
    }

    int main() {
        const std::vector<std::string> assetFiles = {
            "Aim.png", "Boba.png", "Ghost.png", "IMG_3436.PNG", "IMG_3462.PNG",
            "IMG_3463.PNG", "Love.png", "Love2.png", "Love3.png", "Potion.png",
            "RabbitCreatureBoss.png", "RabbitCreatureBoss2.png",
            "RabbitCreatureBoss3.png", "RabbitCreatureBoss4.png",
            "Subject 2.png", "Subject 3.png", "Subject.png", "buunyHeads.png",
            "dodgeVanilla.png", "hit1.png", "hit2.0.png", "reward.png",
            "sweetTreat.png", "sword.png", "vanillaKantana.png", "vanillaKantana2.PNG",
            "vanillaKantana3.png", "vanillaKantana4.PNG", "vanillaKantana4opp.PNG",
            "Pipe.png",
            "killedbuunyHeads2.PNG"
        };

        TextureMap textures;
        for (const std::string& filename : assetFiles) {
            if (!textures[filename].loadFromFile("assets/" + filename)) {
                std::cerr << "Could not load assets/" << filename << '\n';
                return 1;
            }
            textures[filename].setSmooth(false);
        }

        const unsigned int screamSampleRate = 22050;
        const std::vector<sf::Int16> screamSamples = makeBossScreamSamples(screamSampleRate);
        sf::SoundBuffer bossScreamBuffer;
        const bool hasBossScream = bossScreamBuffer.loadFromSamples(
            screamSamples.data(), screamSamples.size(), 1, screamSampleRate);
        sf::Sound bossScream;
        if (hasBossScream) {
            bossScream.setBuffer(bossScreamBuffer);
            bossScream.setVolume(100.0f);
        }

        sf::RenderWindow window(sf::VideoMode(windowWidth, windowHeight), "Vanilla Runner Arcade");
        window.setFramerateLimit(60);
     
       

        const std::vector<std::string> Vanipiguider = {
            "Subject.png", "Subject 2.png", "Subject 3.png"
        };
        const std::vector<std::string> guideDialogue = {
            "Hi! Welcome to\nVanilla's garden!",
            "Find the sword!\nPress J to attack.",
            "Jump on ghosts\nto bounce away!",
            "Collect four treats\nto open the exit."
        };

       const std::vector<std::string> playerFrames = {
            "Love.png", "Love2.png", "Love3.png", "dodgeVanilla.png",
            "vanillaKantana.png", "vanillaKantana2.PNG", "vanillaKantana3.png",
            "vanillaKantana4.PNG"
        };
        const std::vector<std::string> enemyFrames = {
            "Ghost.png", "buunyHeads.png", "IMG_3462.PNG", "IMG_3463.PNG"
        };
        const std::vector<std::string> pickupFrames = {
            "Boba.png", "Potion.png", "reward.png", "sweetTreat.png"
        };
        const std::vector<std::string> attackFrames = {
            "IMG_3436.PNG", "hit1.png", "hit2.0.png"
        };

        sf::Sprite player = makeSprite(textures, "Love.png", 54.0f, 68.0f);
        sf::Sprite guide = makeSprite(textures, Vanipiguider[0], 66.0f, 78.0f);
        guide.setPosition(155.0f, floorY - guide.getGlobalBounds().height / 2.0f);
        sf::Sprite swordPickup = makeSprite(textures, "sword.png", 68.0f, 48.0f);
        sf::Sprite exit = makeSprite(textures, "Aim.png", 48.0f, 58.0f);
        sf::Sprite pipe = makeSprite(textures, "Pipe.png", 76.0f, 92.0f);
        sf::Sprite boss = makeSprite(textures, "RabbitCreatureBoss.png", 130.0f, 160.0f);
        sf::Font guideFont;
        const bool hasGuideFont = guideFont.loadFromFile(
            "/System/Library/Fonts/Supplemental/Arial.ttf");
        sf::Text guideText("", guideFont, 13);
        guideText.setFillColor(sf::Color(90, 55, 80));
        sf::RectangleShape guideBubble(sf::Vector2f(190.0f, 52.0f));
        guideBubble.setPosition(18.0f, 62.0f);
        guideBubble.setFillColor(sf::Color(255, 250, 253));
        guideBubble.setOutlineThickness(3.0f);
        guideBubble.setOutlineColor(sf::Color(235, 135, 180));
        std::vector<sf::RectangleShape> platformsToDraw;
        std::vector<sf::FloatRect> platformBounds;
        std::vector<Enemy> enemies;
        std::vector<Pickup> pickups;
        std::vector<sf::RectangleShape> mazeWalls;
        std::vector<Pickup> mazeItems;
        std::vector<BonusGhost> bonusGhosts;
        std::vector<PotionShot> potionShots;
        std::vector<KillEffect> killEffects;

        int level = 1;
        int lives = startingLives;
        int score = 0;
        int itemsCollected = 0;
        int bonusItemsCollected = 0;
        int potionAmmo = 0;
        int attackIndex = 0;
        float verticalSpeed = 0.0f;
        float attackTimer = 0.0f;
        float attackCooldown = 0.0f;
        float invulnerability = 0.0f;
        float coyoteTimer = 0.0f;
        float jumpBufferTimer = 0.0f;
        int airJumpsRemaining = 1;
        float bossScreamCooldown = 0.0f;
        float bossScreamTimer = 0.0f;
        float bossAttackTimer = 0.0f;
        float bossAttackCooldown = 0.0f;
        float bossDamageCooldown = 0.0f;
        int bossHealth = 8;
        bool grounded = false;
        bool facingRight = true;
        bool hasKatana = false;
        bool bossActive = false;
        bool moveLeftPressed = false;
        bool moveRightPressed = false;
        bool moveUpPressed = false;
        bool moveDownPressed = false;
        bool guideNearby = false;
        bool guideTalking = false;
        std::size_t guideDialogueIndex = 0;
        bool bonusMode = false;
        bool gameOver = false;
        bool gameWon = false;
        std::size_t guideFrame = 0;
        float guideAnimationTimer = 0.0f;
        float bonusGhostSpawnTimer = 0.0f;
        std::string bossCurrentFrame = "RabbitCreatureBoss.png";
        std::string currentFrame = "Love.png";

        auto placePlayerAtStart = [&]() {
            player.setPosition(58.0f, floorY - playerCollisionHeight / 2.0f);
            verticalSpeed = 0.0f;
            grounded = true;
        };

        auto buildLevel = [&]() {
            platformBounds = levelPlatforms(level);
            platformsToDraw.clear();
            for (const sf::FloatRect& bounds : platformBounds) {
                sf::RectangleShape platform(sf::Vector2f(bounds.width, bounds.height));
                platform.setPosition(bounds.left, bounds.top);
                platform.setFillColor(sf::Color(104, 176, 88));
                platformsToDraw.push_back(platform);
            }

            pickups.clear();
            for (int index = 0; index < itemsPerLevel; ++index) {
                const sf::FloatRect& ledge = platformBounds[1 + index % 4];
                const float fraction = index == 3 ? 0.76f : 0.5f;
                sf::Sprite item = makeSprite(textures, pickupFrames[index], 34.0f, 38.0f);
                item.setPosition(ledge.left + ledge.width * fraction, ledge.top - 24.0f);
                pickups.push_back(Pickup{item, false, pickupFrames[index] == "Potion.png"});
            }

            enemies.clear();
            const int enemyCount = std::min(4, 1 + (level - 1) / 4);
            for (int index = 0; index < enemyCount; ++index) {
                const sf::FloatRect& ledge = platformBounds[1 + (index + level - 1) % 4];
                const std::string& enemyName = enemyFrames[(level - 1 + index) % enemyFrames.size()];
                sf::Sprite enemySprite = makeSprite(textures, enemyName, 48.0f, 48.0f);
                const float halfWidth = enemySprite.getGlobalBounds().width / 2.0f;
                const float left = ledge.left + halfWidth;
                const float right = std::max(left, ledge.left + ledge.width - halfWidth);
                enemySprite.setPosition((left + right) / 2.0f,
                    ledge.top - enemySprite.getGlobalBounds().height / 2.0f);
                enemies.push_back(Enemy{enemySprite, left, right,
                    45.0f + level * 4.0f + index * 12.0f, index % 2 == 0 ? 1 : -1, true});
            }

                    bossActive = level == maxLevel;
                    if (bossActive) {
                        potionAmmo = std::max(potionAmmo, 30);
                    }
                    bossHealth = 8;
                    bossScreamCooldown = 2.5f;
                    bossScreamTimer = 0.0f;
                    bossAttackTimer = 0.0f;
                    bossAttackCooldown = 0.0f;
                    bossDamageCooldown = 0.0f;
                    bossCurrentFrame = "RabbitCreatureBoss.png";
                    setFrame(boss, textures, bossCurrentFrame, true, 130.0f, 160.0f, true);
                    boss.setPosition(640.0f, floorY - boss.getGlobalBounds().height / 2.0f);

            exit.setPosition(752.0f, floorY - exit.getGlobalBounds().height / 2.0f);
            pipe.setPosition(752.0f, floorY - pipe.getGlobalBounds().height / 2.0f);
            swordPickup.setPosition(145.0f, floorY - 23.0f);
            itemsCollected = 0;
            placePlayerAtStart();
            currentFrame = hasKatana ? "vanillaKantana.png" : "Love.png";
            setFrame(player, textures, currentFrame, facingRight, 54.0f, 68.0f, true);
        };

        auto buildBonusMaze = [&]() {
            mazeWalls.clear();
            const std::vector<sf::FloatRect> wallRects = {
                sf::FloatRect(0.0f, 86.0f, 800.0f, 14.0f),
                sf::FloatRect(0.0f, 546.0f, 800.0f, 14.0f),
                sf::FloatRect(0.0f, 86.0f, 14.0f, 474.0f),
                sf::FloatRect(786.0f, 86.0f, 14.0f, 474.0f),
                sf::FloatRect(155.0f, 210.0f, 18.0f, 95.0f),
                sf::FloatRect(315.0f, 330.0f, 18.0f, 95.0f),
                sf::FloatRect(475.0f, 210.0f, 18.0f, 95.0f),
                sf::FloatRect(635.0f, 330.0f, 18.0f, 95.0f)
            };
            for (const sf::FloatRect& bounds : wallRects) {
                sf::RectangleShape wall(sf::Vector2f(bounds.width, bounds.height));
                wall.setPosition(bounds.left, bounds.top);
                wall.setFillColor(sf::Color(47, 105, 117));
                mazeWalls.push_back(wall);
            }

            mazeItems.clear();
            const std::array<sf::Vector2f, 12> itemPositions = {{
                sf::Vector2f(65.0f, 145.0f), sf::Vector2f(220.0f, 145.0f),
                sf::Vector2f(350.0f, 145.0f), sf::Vector2f(600.0f, 145.0f),
                sf::Vector2f(75.0f, 330.0f), sf::Vector2f(220.0f, 350.0f),
                sf::Vector2f(345.0f, 340.0f), sf::Vector2f(600.0f, 330.0f),
                sf::Vector2f(75.0f, 500.0f), sf::Vector2f(225.0f, 500.0f),
                sf::Vector2f(475.0f, 500.0f), sf::Vector2f(730.0f, 500.0f)
            }};
            for (std::size_t index = 0; index < itemPositions.size(); ++index) {
                sf::Sprite item = makeSprite(textures, pickupFrames[index % pickupFrames.size()],
                                             24.0f, 24.0f);
                item.setPosition(itemPositions[index]);
                mazeItems.push_back(Pickup{item, false,
                    pickupFrames[index % pickupFrames.size()] == "Potion.png"});
            }
 
            bonusGhosts.clear();
            const std::array<sf::Vector2f, 3> ghostStarts = {{
                sf::Vector2f(735.0f, 135.0f), sf::Vector2f(735.0f, 500.0f),
                sf::Vector2f(610.0f, 340.0f)
            }};
            for (std::size_t index = 0; index < ghostStarts.size(); ++index) {
                sf::Sprite ghost = makeSprite(textures, "Ghost.png", 38.0f, 38.0f);
                ghost.setPosition(ghostStarts[index]);
                bonusGhosts.push_back(BonusGhost{ghost, 42.0f + level * 1.5f, true});
            }

            potionShots.clear();
            killEffects.clear();
            bonusItemsCollected = 0;
            bonusGhostSpawnTimer = 0.0f;
            potionAmmo = 6;
            setFrame(player, textures,
                     hasKatana ? "vanillaKantana.png" : "Love.png",
                     facingRight, 38.0f, 50.0f, true);
            player.setPosition(55.0f, 125.0f);
            verticalSpeed = 0.0f;
            grounded = false;
        };
        buildLevel();

        sf::Clock frameClock;
        auto throwPotion = [&](const sf::Vector2i& mousePixel) {
            if (potionAmmo <= 0 || attackCooldown > 0.0f || gameOver || gameWon) {
                return;
            }

            const sf::Vector2f mousePosition = window.mapPixelToCoords(
                mousePixel, window.getDefaultView());
            sf::Vector2f aimDirection = mousePosition - player.getPosition();
            const float aimLength = std::sqrt(
                aimDirection.x * aimDirection.x + aimDirection.y * aimDirection.y);
            if (aimLength > 0.001f) {
                aimDirection /= aimLength;
            } else {
                aimDirection = sf::Vector2f(facingRight ? 1.0f : -1.0f, 0.0f);
            }
            if (std::abs(aimDirection.x) > 0.05f) {
                facingRight = aimDirection.x > 0.0f;
            }

            sf::Sprite potionShot = makeSprite(textures, "Potion.png", 25.0f, 25.0f);
            potionShot.setPosition(player.getPosition() + aimDirection * 27.0f);
            potionShots.push_back(PotionShot{potionShot, aimDirection * 430.0f, 1.8f});
            --potionAmmo;
            attackCooldown = 0.28f;
        };

        while (window.isOpen()) {
            sf::Event event;
            while (window.pollEvent(event)) {
                if (event.type == sf::Event::Closed) {
                    window.close();
                }
                if (event.type == sf::Event::KeyPressed) {
                    if (event.key.code == sf::Keyboard::Left ||
                        event.key.code == sf::Keyboard::A) {
                        moveLeftPressed = true;
                    }
                    if (event.key.code == sf::Keyboard::Right ||
                        event.key.code == sf::Keyboard::D) {
                        moveRightPressed = true;
                    }
                    if (event.key.code == sf::Keyboard::Up ||
                        event.key.code == sf::Keyboard::W) {
                        moveUpPressed = true;
                    }
                    if (event.key.code == sf::Keyboard::Down ||
                        event.key.code == sf::Keyboard::S) {
                        moveDownPressed = true;
                    }
                    if ((event.key.code == sf::Keyboard::Space ||
                         event.key.code == sf::Keyboard::W ||
                         event.key.code == sf::Keyboard::Up) &&
                        !bonusMode && !gameOver && !gameWon) {
                        jumpBufferTimer = 0.12f;
                    }
                    if ((event.key.code == sf::Keyboard::J || event.key.code == sf::Keyboard::X) &&
                        hasKatana && attackCooldown <= 0.0f && !gameOver && !gameWon) {
                        attackIndex = (attackIndex + 1) % static_cast<int>(attackFrames.size());
                        attackTimer = attackDuration;
                        attackCooldown = 0.48f;
                    }
                    if (event.key.code == sf::Keyboard::F) {
                        throwPotion(sf::Mouse::getPosition(window));
                    }
                    if (event.key.code == sf::Keyboard::E && guideNearby && !gameOver && !gameWon) {
                        if (!guideTalking) {
                            guideTalking = true;
                            guideDialogueIndex = 0;
                        } else {
                            guideDialogueIndex = (guideDialogueIndex + 1) % guideDialogue.size();
                        }
                    }
                    if (event.key.code == sf::Keyboard::R && (gameOver || gameWon)) {
                        level = 1;
                        lives = startingLives;
                        score = 0;
                        hasKatana = false;
                        bonusMode = false;
                        potionAmmo = 0;
                        bonusGhosts.clear();
                        potionShots.clear();
                        mazeItems.clear();
                        gameOver = false;
                        gameWon = false;
                        buildLevel();
                    }
                } else if (event.type == sf::Event::KeyReleased) {
                    if (event.key.code == sf::Keyboard::Left ||
                        event.key.code == sf::Keyboard::A) {
                        moveLeftPressed = false;
                    }
                    if (event.key.code == sf::Keyboard::Right ||
                        event.key.code == sf::Keyboard::D) {
                        moveRightPressed = false;
                    }
                    if (event.key.code == sf::Keyboard::Up ||
                        event.key.code == sf::Keyboard::W) {
                        moveUpPressed = false;
                    }
                    if (event.key.code == sf::Keyboard::Down ||
                        event.key.code == sf::Keyboard::S) {
                        moveDownPressed = false;
                    }
                } else if (event.type == sf::Event::MouseButtonPressed &&
                           event.mouseButton.button == sf::Mouse::Left) {
                    throwPotion(sf::Vector2i(event.mouseButton.x, event.mouseButton.y));
                } else if (event.type == sf::Event::LostFocus) {
                    moveLeftPressed = false;
                    moveRightPressed = false;
                    moveUpPressed = false;
                    moveDownPressed = false;
                }
            }

            const float deltaTime = std::min(frameClock.restart().asSeconds(), 0.04f);
            guideAnimationTimer += deltaTime;
            if (guideAnimationTimer >= 0.55f) {
                guideFrame = (guideFrame + 1) % Vanipiguider.size();
                setFrame(guide, textures, Vanipiguider[guideFrame], true, 66.0f, 78.0f);
                guideAnimationTimer = 0.0f;
            }
            guideNearby = !bonusMode &&
                std::abs(player.getPosition().x - guide.getPosition().x) < 125.0f &&
                std::abs(player.getPosition().y - guide.getPosition().y) < 100.0f;
            if (!guideNearby) {
                guideTalking = false;
            }
            attackTimer = std::max(0.0f, attackTimer - deltaTime);
            attackCooldown = std::max(0.0f, attackCooldown - deltaTime);
            invulnerability = std::max(0.0f, invulnerability - deltaTime);

            if (!gameOver && !gameWon) {
                if (bonusMode) {
                    bonusGhostSpawnTimer += deltaTime;
                    for (KillEffect& effect : killEffects) {
                        effect.lifetime -= deltaTime;
                    }
                    killEffects.erase(std::remove_if(killEffects.begin(), killEffects.end(),
                        [](const KillEffect& effect) { return effect.lifetime <= 0.0f; }),
                        killEffects.end());

                    sf::Vector2f direction(0.0f, 0.0f);
                    if (moveLeftPressed) {
                        direction.x -= 1.0f;
                        facingRight = false;
                    }
                    if (moveRightPressed) {
                        direction.x += 1.0f;
                        facingRight = true;
                    }
                    if (moveUpPressed) {
                        direction.y -= 1.0f;
                    }
                    if (moveDownPressed) {
                        direction.y += 1.0f;
                    }
                    const float directionLength = std::sqrt(
                        direction.x * direction.x + direction.y * direction.y);
                    if (directionLength > 0.0f) {
                        direction /= directionLength;
                    }

                    const float mazeMoveX = direction.x * 150.0f * deltaTime;
                    const float mazeMoveY = direction.y * 150.0f * deltaTime;
                    player.move(mazeMoveX, 0.0f);
                    if (touchesWall(player, mazeWalls, 0.38f, 0.38f)) {
                        player.move(-mazeMoveX, 0.0f);
                    }
                    player.move(0.0f, mazeMoveY);
                    if (touchesWall(player, mazeWalls, 0.38f, 0.38f)) {
                        player.move(0.0f, -mazeMoveY);
                    }

                    if (bonusGhostSpawnTimer >= 3.5f && bonusGhosts.size() < 6) {
                        const std::size_t nextGhost = bonusGhosts.size();
                        const std::array<sf::Vector2f, 4> spawnPoints = {{
                            sf::Vector2f(735.0f, 125.0f), sf::Vector2f(735.0f, 510.0f),
                            sf::Vector2f(390.0f, 125.0f), sf::Vector2f(390.0f, 510.0f)
                        }};
                        sf::Sprite ghost = makeSprite(textures, "Ghost.png", 38.0f, 38.0f);
                        ghost.setPosition(spawnPoints[nextGhost % spawnPoints.size()]);
                        bonusGhosts.push_back(BonusGhost{ghost, 42.0f + level * 1.5f, true});
                        bonusGhostSpawnTimer = 0.0f;
                    }

                    for (BonusGhost& ghost : bonusGhosts) {
                        if (!ghost.alive) {
                            continue;
                        }
                        const sf::Vector2f playerPosition = player.getPosition();
                        const sf::Vector2f ghostPosition = ghost.sprite.getPosition();
                        sf::Vector2f chase(playerPosition.x - ghostPosition.x,
                                           playerPosition.y - ghostPosition.y);
                        const float chaseLength = std::sqrt(chase.x * chase.x + chase.y * chase.y);
                        if (chaseLength > 0.0f) {
                            chase /= chaseLength;
                            const float chaseX = chase.x * ghost.speed * deltaTime;
                            const float chaseY = chase.y * ghost.speed * deltaTime;
                            ghost.sprite.move(chaseX, 0.0f);
                            if (touchesWall(ghost.sprite, mazeWalls)) {
                                ghost.sprite.move(-chaseX, 0.0f);
                            }
                            ghost.sprite.move(0.0f, chaseY);
                            if (touchesWall(ghost.sprite, mazeWalls)) {
                                ghost.sprite.move(0.0f, -chaseY);
                            }
                        }
                        if (invulnerability <= 0.0f &&
                            playerHitBounds(player, 0.2f, 0.2f).intersects(
                                hitBounds(ghost.sprite, 0.2f, 0.2f))) {
                            --lives;
                            invulnerability = 1.0f;
                            player.setPosition(55.0f, 125.0f);
                            if (lives <= 0) {
                                gameOver = true;
                            }
                        }
                    }

                    for (auto shot = potionShots.begin(); shot != potionShots.end();) {
                        shot->sprite.move(shot->velocity.x * deltaTime,
                                          shot->velocity.y * deltaTime);
                        shot->lifetime -= deltaTime;
                        bool removed = shot->lifetime <= 0.0f ||
                            touchesWall(shot->sprite, mazeWalls);
                        if (!removed) {
                            for (BonusGhost& ghost : bonusGhosts) {
                                if (ghost.alive && hitBounds(shot->sprite, 0.15f, 0.15f).intersects(
                                        hitBounds(ghost.sprite, 0.2f, 0.2f))) {
                                    ghost.alive = false;
                                    ++score;
                                    sf::Sprite burst = makeSprite(textures,
                                        "killedbuunyHeads2.PNG", 42.0f, 42.0f);
                                    burst.setPosition(ghost.sprite.getPosition());
                                    killEffects.push_back(KillEffect{burst, 0.35f});
                                    removed = true;
                                    break;
                                }
                            }
                        }
                        if (removed) {
                            shot = potionShots.erase(shot);
                        } else {
                            ++shot;
                        }
                    }

                    for (Pickup& item : mazeItems) {
                        if (!item.collected && playerHitBounds(player, 0.2f, 0.2f).intersects(
                                hitBounds(item.sprite, 0.15f, 0.15f))) {
                            item.collected = true;
                            ++bonusItemsCollected;
                            score += 10;
                            if (item.grantsPotion) {
                                potionAmmo += 2;
                            }
                        }
                    }

                    if (bonusItemsCollected >= 12 &&
                        playerHitBounds(player, 0.2f, 0.2f).intersects(
                            hitBounds(pipe, 0.15f, 0.1f))) {
                        bonusMode = false;
                        level = std::min(maxLevel, level + 3);
                        lives = std::min(startingLives, lives + 1);
                        potionShots.clear();
                        bonusGhosts.clear();
                        killEffects.clear();
                        buildLevel();
                    }
                } else {
                float horizontalSpeed = 0.0f;
                if (moveLeftPressed) {
                    horizontalSpeed -= 230.0f;
                    facingRight = false;
                }
                if (moveRightPressed) {
                    horizontalSpeed += 230.0f;
                    facingRight = true;
                }

                jumpBufferTimer = std::max(0.0f, jumpBufferTimer - deltaTime);
                if (grounded) {
                    coyoteTimer = 0.12f;
                    airJumpsRemaining = 1;
                } else {
                    coyoteTimer = std::max(0.0f, coyoteTimer - deltaTime);
                }

                if (jumpBufferTimer > 0.0f) {
                    if (coyoteTimer > 0.0f) {
                        verticalSpeed = -570.0f;
                        airJumpsRemaining = 1;
                        jumpBufferTimer = 0.0f;
                        coyoteTimer = 0.0f;
                        grounded = false;
                    } else if (airJumpsRemaining > 0) {
                        verticalSpeed = -510.0f;
                        --airJumpsRemaining;
                        jumpBufferTimer = 0.0f;
                        grounded = false;
                    } else {
                        jumpBufferTimer = 0.0f;
                    }
                }

                const sf::FloatRect beforePhysicsMove = playerCollisionBounds(player);
                const float previousBottom = beforePhysicsMove.top + beforePhysicsMove.height;
                player.move(horizontalSpeed * deltaTime, 0.0f);

                sf::FloatRect playerBounds = playerCollisionBounds(player);
                sf::Vector2f playerPosition = player.getPosition();
                playerPosition.x = std::max(playerBounds.width / 2.0f,
                    std::min(playerPosition.x, windowWidth - playerBounds.width / 2.0f));
                player.setPosition(playerPosition);

                grounded = false;
                const int verticalSteps = std::max(1,
                    static_cast<int>(std::ceil(std::abs(verticalSpeed * deltaTime) / 4.0f)));
                const float verticalStepTime = deltaTime / verticalSteps;

                for (int step = 0; step < verticalSteps; ++step) {
                    const sf::FloatRect beforeStep = playerCollisionBounds(player);
                    const float previousBottom = beforeStep.top + beforeStep.height;
                    player.move(0.0f, verticalSpeed * verticalStepTime);
                    verticalSpeed += 1150.0f * verticalStepTime;
                    playerBounds = playerCollisionBounds(player);

                    if (verticalSpeed >= 0.0f) {
                        bool landed = false;
                        for (const sf::FloatRect& platform : platformBounds) {
                            const bool overlapsX = playerBounds.left < platform.left + platform.width &&
                                playerBounds.left + playerBounds.width > platform.left;
                            const float currentBottom = playerBounds.top + playerBounds.height;
                            if (overlapsX && previousBottom <= platform.top + 2.0f &&
                                currentBottom >= platform.top) {
                                player.setPosition(player.getPosition().x,
                                    platform.top - playerBounds.height / 2.0f);
                                verticalSpeed = 0.0f;
                                grounded = true;
                                airJumpsRemaining = 1;
                                landed = true;
                                break;
                            }
                        }
                        if (landed) {
                            break;
                        }
                    }
                }

                playerBounds = playerCollisionBounds(player);
                const float currentBottom = playerBounds.top + playerBounds.height;

                bool stompedEnemy = false;
                for (Enemy& enemy : enemies) {
                    if (!enemy.alive) {
                        continue;
                    }
                    const float playerDeltaX = player.getPosition().x - enemy.sprite.getPosition().x;
                    const float playerDeltaY = std::abs(
                        player.getPosition().y - enemy.sprite.getPosition().y);
                    if (std::abs(playerDeltaX) < 210.0f && playerDeltaY < 115.0f) {
                        enemy.direction = playerDeltaX < 0.0f ? -1 : 1;
                    }
                    enemy.sprite.move(enemy.speed * enemy.direction * deltaTime, 0.0f);
                    const float enemyX = enemy.sprite.getPosition().x;
                    if (enemyX <= enemy.leftLimit) {
                        enemy.sprite.setPosition(enemy.leftLimit, enemy.sprite.getPosition().y);
                        enemy.direction = 1;
                    } else if (enemyX >= enemy.rightLimit) {
                        enemy.sprite.setPosition(enemy.rightLimit, enemy.sprite.getPosition().y);
                        enemy.direction = -1;
                    }
                    if (enemyX <= enemy.leftLimit || enemyX >= enemy.rightLimit ||
                        std::abs(playerDeltaX) < 210.0f && playerDeltaY < 115.0f) {
                        const float scaleX = std::abs(enemy.sprite.getScale().x);
                        enemy.sprite.setScale(enemy.direction > 0 ? scaleX : -scaleX,
                                              enemy.sprite.getScale().y);
                    }

                    const sf::FloatRect playerHit = playerHitBounds(player, 0.24f, 0.15f);
                    const sf::FloatRect enemyHit = hitBounds(enemy.sprite, 0.2f, 0.2f);
                    const sf::FloatRect enemyBounds = enemy.sprite.getGlobalBounds();
                    sf::FloatRect attackHit = playerHit;
                    attackHit.width = 70.0f;
                    attackHit.height += 24.0f;
                    attackHit.top -= 12.0f;
                    attackHit.left = facingRight ? playerHit.left + playerHit.width - 4.0f
                                                 : playerHit.left - attackHit.width + 4.0f;
                    if (attackTimer > 0.0f && attackHit.intersects(enemyHit)) {
                        enemy.alive = false;
                        ++score;
                    } else if (!stompedEnemy && verticalSpeed > 0.0f &&
                               previousBottom <= enemyBounds.top + 10.0f &&
                               currentBottom >= enemyBounds.top &&
                               playerHit.left < enemyHit.left + enemyHit.width &&
                               playerHit.left + playerHit.width > enemyHit.left) {
                        enemy.alive = false;
                        ++score;
                        stompedEnemy = true;
                        player.setPosition(player.getPosition().x,
                            enemyBounds.top - playerBounds.height / 2.0f);
                        verticalSpeed = -380.0f;
                        grounded = false;
                    } else if (!stompedEnemy && invulnerability <= 0.0f &&
                               playerHit.intersects(enemyHit)) {
                        --lives;
                        invulnerability = 1.0f;
                        const float knockback = player.getPosition().x < enemy.sprite.getPosition().x
                            ? -28.0f : 28.0f;
                        player.move(knockback, 0.0f);
                        verticalSpeed = -260.0f;
                        grounded = false;
                        if (lives <= 0) {
                            gameOver = true;
                        }
                    }
                }

                for (auto shot = potionShots.begin(); shot != potionShots.end();) {
                    shot->sprite.move(shot->velocity.x * deltaTime,
                                      shot->velocity.y * deltaTime);
                    shot->lifetime -= deltaTime;
                    const float shotX = shot->sprite.getPosition().x;
                    bool removed = shot->lifetime <= 0.0f || shotX < -30.0f ||
                        shotX > windowWidth + 30.0f;

                    if (!removed) {
                        for (Enemy& enemy : enemies) {
                            if (enemy.alive && hitBounds(shot->sprite, 0.15f, 0.15f).intersects(
                                    hitBounds(enemy.sprite, 0.2f, 0.2f))) {
                                enemy.alive = false;
                                ++score;
                                removed = true;
                                break;
                            }
                        }
                    }

                    if (!removed && bossActive && bossHealth > 0 && bossDamageCooldown <= 0.0f &&
                        hitBounds(shot->sprite, 0.15f, 0.15f).intersects(
                            hitBounds(boss, 0.12f, 0.08f))) {
                        --bossHealth;
                        bossDamageCooldown = 0.42f;
                        score += 5;
                        removed = true;
                    }

                    if (removed) {
                        shot = potionShots.erase(shot);
                    } else {
                        ++shot;
                    }
                }

                if (bossActive && bossHealth > 0) {
                    bossScreamCooldown -= deltaTime;
                    bossScreamTimer = std::max(0.0f, bossScreamTimer - deltaTime);
                    bossAttackTimer = std::max(0.0f, bossAttackTimer - deltaTime);
                    bossAttackCooldown = std::max(0.0f, bossAttackCooldown - deltaTime);
                    bossDamageCooldown = std::max(0.0f, bossDamageCooldown - deltaTime);

                    const float playerDeltaX = player.getPosition().x - boss.getPosition().x;
                    const float playerDistance = std::abs(playerDeltaX);
                    const bool playerIsLeft = playerDeltaX < 0.0f;
                    if (playerDistance > 72.0f) {
                        const float bossDirection = playerIsLeft ? -1.0f : 1.0f;
                        boss.move(bossDirection * 62.0f * deltaTime, 0.0f);
                    }

                    if (bossScreamCooldown <= 0.0f) {
                        bossScreamTimer = 0.95f;
                        bossScreamCooldown = 6.0f;
                        if (hasBossScream) {
                            bossScream.stop();
                            bossScream.play();
                        }

                        const int livingEnemyCount = static_cast<int>(std::count_if(
                            enemies.begin(), enemies.end(),
                            [](const Enemy& enemy) { return enemy.alive; }));
                        for (int spawnIndex = 0; spawnIndex < 2 &&
                             livingEnemyCount + spawnIndex < 8; ++spawnIndex) {
                            sf::Sprite minion = makeSprite(textures, "Ghost.png", 42.0f, 42.0f);
                            const float spawnOffset = spawnIndex == 0 ? -95.0f : 95.0f;
                            const float spawnX = std::max(30.0f, std::min(770.0f,
                                boss.getPosition().x + spawnOffset));
                            const float halfWidth = minion.getGlobalBounds().width / 2.0f;
                            const float leftLimit = std::max(20.0f, spawnX - 80.0f);
                            const float rightLimit = std::min(780.0f, spawnX + 80.0f);
                            minion.setPosition(spawnX,
                                floorY - minion.getGlobalBounds().height / 2.0f);
                            const int direction = player.getPosition().x < spawnX ? -1 : 1;
                            minion.setScale(direction > 0 ? std::abs(minion.getScale().x)
                                                         : -std::abs(minion.getScale().x),
                                            minion.getScale().y);
                            enemies.push_back(Enemy{minion,
                                std::max(20.0f, leftLimit + halfWidth),
                                std::max(leftLimit + halfWidth, rightLimit - halfWidth),
                                92.0f, direction, true});
                        }
                    }

                    if (playerDistance < 118.0f &&
                        std::abs(player.getPosition().y - boss.getPosition().y) < 100.0f &&
                        bossAttackCooldown <= 0.0f) {
                        bossAttackTimer = 0.65f;
                        bossAttackCooldown = 1.35f;
                    }

                    const sf::FloatRect playerHitForBoss = playerHitBounds(player, 0.24f, 0.15f);
                    sf::FloatRect playerAttackHit = playerHitForBoss;
                    playerAttackHit.width = 70.0f;
                    playerAttackHit.left = facingRight
                        ? playerHitForBoss.left + playerHitForBoss.width - 4.0f
                        : playerHitForBoss.left - playerAttackHit.width + 4.0f;
                    if (attackTimer > 0.0f && bossDamageCooldown <= 0.0f &&
                        playerAttackHit.intersects(hitBounds(boss, 0.12f, 0.08f))) {
                        --bossHealth;
                        bossDamageCooldown = 0.42f;
                        score += 5;
                    }

                    if (bossAttackTimer > 0.0f && bossAttackTimer <= 0.32f &&
                        invulnerability <= 0.0f &&
                        playerHitBounds(player, 0.2f, 0.15f).intersects(
                            hitBounds(boss, 0.12f, 0.08f))) {
                        --lives;
                        invulnerability = 1.0f;
                        player.move(playerIsLeft ? -34.0f : 34.0f, 0.0f);
                        verticalSpeed = -280.0f;
                        grounded = false;
                        if (lives <= 0) {
                            gameOver = true;
                        }
                    }

                    const std::string nextBossFrame = bossScreamTimer > 0.0f
                        ? "RabbitCreatureBoss4.png"
                        : (bossAttackTimer > 0.32f ? "RabbitCreatureBoss2.png"
                           : (bossAttackTimer > 0.0f ? "RabbitCreatureBoss3.png"
                                                     : "RabbitCreatureBoss.png"));
                    if (nextBossFrame != bossCurrentFrame) {
                        bossCurrentFrame = nextBossFrame;
                        setFrame(boss, textures, bossCurrentFrame, playerIsLeft,
                                 130.0f, 160.0f, true);
                    } else {
                        const float bossScaleX = std::abs(boss.getScale().x);
                        boss.setScale(playerIsLeft ? bossScaleX : -bossScaleX,
                                      boss.getScale().y);
                    }
                }

                for (Pickup& pickup : pickups) {
                    if (!pickup.collected && playerHitBounds(player, 0.2f, 0.15f).intersects(
                            hitBounds(pickup.sprite, 0.15f, 0.15f))) {
                        pickup.collected = true;
                        ++itemsCollected;
                        score += 10;
                        lives = std::min(startingLives, lives + 1);
                        if (pickup.grantsPotion) {
                            potionAmmo += 2;
                        }
                    }
                }

                if (!hasKatana && playerHitBounds(player, 0.2f, 0.15f).intersects(
                        hitBounds(swordPickup, 0.1f, 0.1f))) {
                    hasKatana = true;
                    currentFrame = "vanillaKantana.png";
                    setFrame(player, textures, currentFrame, facingRight, 54.0f, 68.0f, true);
                }

                if (player.getPosition().y > windowHeight + 60.0f) {
                    --lives;
                    if (lives <= 0) {
                        gameOver = true;
                    } else {
                        placePlayerAtStart();
                        invulnerability = 1.0f;
                    }
                }

                const bool shortcutLevel = level == 5 || level == 10;
                const sf::FloatRect goalBounds = shortcutLevel
                    ? hitBounds(pipe, 0.15f, 0.1f) : hitBounds(exit, 0.15f, 0.1f);
                if (itemsCollected == itemsPerLevel &&
                    playerHitBounds(player, 0.2f, 0.15f).intersects(goalBounds)) {
                    if (shortcutLevel) {
                        bonusMode = true;
                        guideTalking = false;
                        buildBonusMaze();
                    } else if (level == maxLevel) {
                        gameWon = bossHealth <= 0;
                    } else {
                        ++level;
                        lives = std::min(startingLives, lives + 1);
                        buildLevel();
                    }
                }

                std::string nextFrame = hasKatana ? "vanillaKantana.png" : "Love.png";
                if (attackTimer > 0.0f) {
                    const float progress = 1.0f - attackTimer / attackDuration;
                    const std::size_t frameOffset = std::min(attackFrames.size() - 1,
                        static_cast<std::size_t>(progress * attackFrames.size()));
                    const std::size_t frameIndex =
                        (static_cast<std::size_t>(attackIndex) + frameOffset) % attackFrames.size();
                    nextFrame = attackFrames[frameIndex];
                } else if (!grounded) {
                    nextFrame = hasKatana ? "vanillaKantana2.PNG" : "dodgeVanilla.png";
                } else if (std::abs(horizontalSpeed) > 0.0f) {
                    if (hasKatana) {
                        nextFrame = facingRight
                            ? "vanillaKantana4opp.PNG" : "vanillaKantana4.PNG";
                    } else {
                        nextFrame = "Love2.png";
                    }
                }

                if (nextFrame != currentFrame) {
                    currentFrame = nextFrame;
                    const bool frameHasBuiltInDirection =
                        currentFrame == "vanillaKantana4.PNG" ||
                        currentFrame == "vanillaKantana4opp.PNG";
                    const bool isAttackFrame = std::find(attackFrames.begin(), attackFrames.end(),
                                                         currentFrame) != attackFrames.end();
                    setFrame(player, textures, currentFrame,
                             frameHasBuiltInDirection ? true : facingRight,
                             54.0f, 68.0f, !isAttackFrame);
                } else {
                    const float scaleX = std::abs(player.getScale().x);
                    const bool frameHasBuiltInDirection =
                        currentFrame == "vanillaKantana4.PNG" ||
                        currentFrame == "vanillaKantana4opp.PNG";
                    player.setScale((frameHasBuiltInDirection || facingRight) ? scaleX : -scaleX,
                                    player.getScale().y);
                }
                }
            }

            sf::View worldView = window.getDefaultView();
            if (bossScreamTimer > 0.0f) {
                const float shakeFade = std::min(1.0f, bossScreamTimer / 0.18f);
                const float shakeStrength = 8.0f * shakeFade;
                worldView.move(std::sin(bossScreamTimer * 91.0f) * shakeStrength,
                               std::cos(bossScreamTimer * 73.0f) * shakeStrength * 0.65f);
            }
            window.setView(worldView);
            window.clear(sf::Color(174, 222, 241));
            sf::ConvexShape farHill;
            farHill.setPointCount(10);
            farHill.setPoint(0, sf::Vector2f(0.0f, 390.0f));
            farHill.setPoint(1, sf::Vector2f(90.0f, 355.0f));
            farHill.setPoint(2, sf::Vector2f(210.0f, 335.0f));
            farHill.setPoint(3, sf::Vector2f(350.0f, 335.0f));
            farHill.setPoint(4, sf::Vector2f(490.0f, 355.0f));
            farHill.setPoint(5, sf::Vector2f(620.0f, 375.0f));
            farHill.setPoint(6, sf::Vector2f(720.0f, 365.0f));
            farHill.setPoint(7, sf::Vector2f(800.0f, 350.0f));
            farHill.setPoint(8, sf::Vector2f(800.0f, 548.0f));
            farHill.setPoint(9, sf::Vector2f(0.0f, 548.0f));
            farHill.setFillColor(sf::Color(122, 196, 146));
            window.draw(farHill);
            sf::ConvexShape nearHill;
            nearHill.setPointCount(10);
            nearHill.setPoint(0, sf::Vector2f(0.0f, 470.0f));
            nearHill.setPoint(1, sf::Vector2f(100.0f, 450.0f));
            nearHill.setPoint(2, sf::Vector2f(235.0f, 445.0f));
            nearHill.setPoint(3, sf::Vector2f(360.0f, 465.0f));
            nearHill.setPoint(4, sf::Vector2f(475.0f, 495.0f));
            nearHill.setPoint(5, sf::Vector2f(600.0f, 505.0f));
            nearHill.setPoint(6, sf::Vector2f(710.0f, 485.0f));
            nearHill.setPoint(7, sf::Vector2f(800.0f, 465.0f));
            nearHill.setPoint(8, sf::Vector2f(800.0f, 548.0f));
            nearHill.setPoint(9, sf::Vector2f(0.0f, 548.0f));
            nearHill.setFillColor(sf::Color(92, 176, 117));
            window.draw(nearHill);

            sf::RectangleShape toriiTop(sf::Vector2f(102.0f, 12.0f));
            toriiTop.setPosition(640.0f, 350.0f);
            toriiTop.setFillColor(sf::Color(207, 97, 112));
            window.draw(toriiTop);
            sf::RectangleShape toriiCross(sf::Vector2f(82.0f, 8.0f));
            toriiCross.setPosition(650.0f, 370.0f);
            toriiCross.setFillColor(sf::Color(207, 97, 112));
            window.draw(toriiCross);
            sf::RectangleShape toriiLeft(sf::Vector2f(8.0f, 64.0f));
            toriiLeft.setPosition(654.0f, 370.0f);
            toriiLeft.setFillColor(sf::Color(207, 97, 112));
            window.draw(toriiLeft);
            sf::RectangleShape toriiRight(sf::Vector2f(8.0f, 64.0f));
            toriiRight.setPosition(720.0f, 370.0f);
            toriiRight.setFillColor(sf::Color(207, 97, 112));
            window.draw(toriiRight);

            if (!bonusMode) {
            for (std::size_t index = 0; index < platformsToDraw.size(); ++index) {
                window.draw(platformsToDraw[index]);
                const sf::FloatRect bounds = platformBounds[index];
                sf::RectangleShape grass(sf::Vector2f(bounds.width, 5.0f));
                grass.setPosition(bounds.left, bounds.top);
                grass.setFillColor(sf::Color(142, 209, 113));
                window.draw(grass);
            }

            window.draw(guide);
            if (guideNearby) {
                const sf::FloatRect guideBounds = guide.getGlobalBounds();
                float bubbleX = guideBounds.left + guideBounds.width + 8.0f;
                if (bubbleX + guideBubble.getSize().x > windowWidth - 12.0f) {
                    bubbleX = std::max(12.0f,
                        guideBounds.left - guideBubble.getSize().x - 8.0f);
                }
                guideBubble.setPosition(bubbleX,
                    std::max(12.0f, guideBounds.top - guideBubble.getSize().y - 12.0f));
                window.draw(guideBubble);
                if (hasGuideFont) {
                    guideText.setString(guideTalking
                        ? guideDialogue[guideDialogueIndex]
                        : "Press E to talk.");
                    guideText.setPosition(bubbleX + 12.0f, guideBubble.getPosition().y + 11.0f);
                    window.draw(guideText);
                }
            }

            for (const Pickup& pickup : pickups) {
                if (!pickup.collected) {
                    window.draw(pickup.sprite);
                }
            }
            for (const Enemy& enemy : enemies) {
                if (enemy.alive) {
                    window.draw(enemy.sprite);
                }
            }
            for (const PotionShot& shot : potionShots) {
                window.draw(shot.sprite);
            }
            if (bossActive && bossHealth > 0) {
                window.draw(boss);
            }

            if (!hasKatana) {
                window.draw(swordPickup);
            }

            if (level == 5 || level == 10) {
                pipe.setColor(itemsCollected == itemsPerLevel ? sf::Color::White
                                                               : sf::Color(145, 145, 155, 190));
                window.draw(pipe);
            } else {
                exit.setColor(itemsCollected == itemsPerLevel ? sf::Color::White
                                                               : sf::Color(145, 145, 155, 190));
                window.draw(exit);
            }

            window.draw(player);
            } else {
                sf::RectangleShape mazeFloor(sf::Vector2f(772.0f, 446.0f));
                mazeFloor.setPosition(14.0f, 100.0f);
                mazeFloor.setFillColor(sf::Color(39, 78, 105));
                window.draw(mazeFloor);

                for (const sf::RectangleShape& wall : mazeWalls) {
                    window.draw(wall);
                 }
                for (const Pickup& item : mazeItems) {
                    if (!item.collected) {
                        window.draw(item.sprite);
                    }
                }
                for (const BonusGhost& ghost : bonusGhosts) {
                    if (ghost.alive) {
                        window.draw(ghost.sprite);
                    }
                }
                for (const PotionShot& shot : potionShots) {
                    window.draw(shot.sprite);
                }
                for (const KillEffect& effect : killEffects) {
                    sf::Sprite burst = effect.sprite;
                    burst.setColor(sf::Color(255, 255, 255,
                        static_cast<sf::Uint8>(255.0f * effect.lifetime / 0.35f)));
                    window.draw(burst);
                }

                pipe.setColor(bonusItemsCollected >= 12 ? sf::Color::White
                                                         : sf::Color(145, 145, 155, 190));
                window.draw(pipe);
                window.draw(player);
                if (hasGuideFont) {
                    guideText.setString("BONUS MAZE\nCollect all 12 treats. Click/F throws potions.");
                    guideText.setPosition(486.0f, 55.0f);
                    window.draw(guideText);
                }
            }

            window.setView(window.getDefaultView());
            if (potionAmmo > 0 && !gameOver && !gameWon) {
                const sf::Vector2i mousePixel = sf::Mouse::getPosition(window);
                const sf::Vector2u windowSize = window.getSize();
                if (mousePixel.x >= 0 && mousePixel.y >= 0 &&
                    static_cast<unsigned int>(mousePixel.x) < windowSize.x &&
                    static_cast<unsigned int>(mousePixel.y) < windowSize.y) {
                    const sf::Vector2f aimPosition = window.mapPixelToCoords(
                        mousePixel, window.getDefaultView());
                    sf::CircleShape reticle(8.0f);
                    reticle.setOrigin(8.0f, 8.0f);
                    reticle.setPosition(aimPosition);
                    reticle.setFillColor(sf::Color::Transparent);
                    reticle.setOutlineThickness(2.0f);
                    reticle.setOutlineColor(sf::Color(235, 90, 150));
                    window.draw(reticle);

                    sf::RectangleShape reticleHorizontal(sf::Vector2f(22.0f, 2.0f));
                    reticleHorizontal.setOrigin(11.0f, 1.0f);
                    reticleHorizontal.setPosition(aimPosition);
                    reticleHorizontal.setFillColor(sf::Color(120, 45, 80));
                    window.draw(reticleHorizontal);
                    sf::RectangleShape reticleVertical(sf::Vector2f(2.0f, 22.0f));
                    reticleVertical.setOrigin(1.0f, 11.0f);
                    reticleVertical.setPosition(aimPosition);
                    reticleVertical.setFillColor(sf::Color(120, 45, 80));
                    window.draw(reticleVertical);
                }
            }
            const sf::Color healthOutline(214, 94, 145);
            const sf::Color healthFill(246, 119, 169);
            const sf::Color healthTrack(255, 220, 235);
            sf::CircleShape heartLobe(6.0f);
            heartLobe.setFillColor(healthFill);
            heartLobe.setPosition(16.0f, 17.0f);
            window.draw(heartLobe);
            heartLobe.setPosition(27.0f, 17.0f);
            window.draw(heartLobe);
            sf::ConvexShape heartTip;
            heartTip.setPointCount(3);
            heartTip.setPoint(0, sf::Vector2f(0.0f, 0.0f));
            heartTip.setPoint(1, sf::Vector2f(24.0f, 0.0f));
            heartTip.setPoint(2, sf::Vector2f(12.0f, 13.0f));
            heartTip.setPosition(15.0f, 22.0f);
            heartTip.setFillColor(healthFill);
            window.draw(heartTip);

            sf::CircleShape healthEnd(12.0f);
            healthEnd.setFillColor(healthOutline);
            healthEnd.setPosition(38.0f, 16.0f);
            window.draw(healthEnd);
            healthEnd.setPosition(151.0f, 16.0f);
            window.draw(healthEnd);
            sf::RectangleShape healthFrame(sf::Vector2f(113.0f, 24.0f));
            healthFrame.setPosition(50.0f, 16.0f);
            healthFrame.setFillColor(healthOutline);
            window.draw(healthFrame);

            sf::CircleShape healthTrackEnd(8.0f);
            healthTrackEnd.setFillColor(healthTrack);
            healthTrackEnd.setPosition(42.0f, 20.0f);
            window.draw(healthTrackEnd);
            healthTrackEnd.setPosition(151.0f, 20.0f);
            window.draw(healthTrackEnd);
            sf::RectangleShape healthTrackBar(sf::Vector2f(109.0f, 16.0f));
            healthTrackBar.setPosition(50.0f, 20.0f);
            healthTrackBar.setFillColor(healthTrack);
            window.draw(healthTrackBar);

            const float healthRatio = static_cast<float>(std::max(0, lives)) /
                static_cast<float>(startingLives);
            if (healthRatio > 0.0f) {
                const float fillWidth = 109.0f * healthRatio;
                sf::RectangleShape healthBar(sf::Vector2f(fillWidth, 10.0f));
                healthBar.setPosition(50.0f, 23.0f);
                healthBar.setFillColor(healthFill);
                window.draw(healthBar);
                sf::CircleShape healthBarEnd(5.0f);
                healthBarEnd.setFillColor(healthFill);
                healthBarEnd.setPosition(45.0f + fillWidth, 23.0f);
                window.draw(healthBarEnd);
            }

            if (hasGuideFont) {
                sf::Text healthCount(std::to_string(std::max(0, lives)) + "/" +
                                     std::to_string(startingLives), guideFont, 14);
                healthCount.setPosition(171.0f, 17.0f);
                healthCount.setFillColor(healthOutline);
                window.draw(healthCount);

                sf::RectangleShape scorePanel(sf::Vector2f(142.0f, 34.0f));
                scorePanel.setPosition(windowWidth - 156.0f, 14.0f);
                scorePanel.setFillColor(sf::Color(255, 242, 248, 235));
                scorePanel.setOutlineThickness(2.0f);
                scorePanel.setOutlineColor(healthOutline);
                window.draw(scorePanel);

                sf::Text scoreText("SCORE  " + std::to_string(score), guideFont, 17);
                scoreText.setPosition(windowWidth - 145.0f, 19.0f);
                scoreText.setFillColor(sf::Color(90, 55, 80));
                window.draw(scoreText);
            }

            if (gameOver) {
                sf::RectangleShape gameOverShade(sf::Vector2f(800.0f, 600.0f));
                gameOverShade.setFillColor(sf::Color(42, 28, 48, 190));
                window.draw(gameOverShade);

                sf::RectangleShape gameOverPanel(sf::Vector2f(430.0f, 230.0f));
                gameOverPanel.setPosition(185.0f, 185.0f);
                gameOverPanel.setFillColor(sf::Color(255, 242, 248));
                gameOverPanel.setOutlineThickness(5.0f);
                gameOverPanel.setOutlineColor(sf::Color(237, 87, 140));
                window.draw(gameOverPanel);

                if (hasGuideFont) {
                    sf::Text gameOverTitle("GAME OVER", guideFont, 34);
                    gameOverTitle.setPosition(302.0f, 220.0f);
                    gameOverTitle.setFillColor(sf::Color(188, 66, 112));
                    window.draw(gameOverTitle);

                    sf::Text finalScore("Final Score: " + std::to_string(score), guideFont, 20);
                    finalScore.setPosition(318.0f, 285.0f);
                    finalScore.setFillColor(sf::Color(90, 55, 80));
                    window.draw(finalScore);

                    sf::Text restartPrompt("Press R to try again", guideFont, 18);
                    restartPrompt.setPosition(310.0f, 335.0f);
                    restartPrompt.setFillColor(sf::Color(237, 87, 140));
                    window.draw(restartPrompt);
                }
            } else if (bossActive && bossHealth > 0) {
                sf::RectangleShape bossHealthBack(sf::Vector2f(190.0f, 16.0f));
                bossHealthBack.setPosition(300.0f, 18.0f);
                bossHealthBack.setFillColor(sf::Color(90, 48, 65));
                bossHealthBack.setOutlineThickness(2.0f);
                bossHealthBack.setOutlineColor(sf::Color(255, 220, 235));
                window.draw(bossHealthBack);
                sf::RectangleShape bossHealthFill(sf::Vector2f(
                    186.0f * static_cast<float>(bossHealth) / 8.0f, 12.0f));
                bossHealthFill.setPosition(302.0f, 20.0f);
                bossHealthFill.setFillColor(sf::Color(201, 72, 98));
                window.draw(bossHealthFill);
                if (hasGuideFont) {
                    sf::Text bossLabel("FINAL BOSS", guideFont, 12);
                    bossLabel.setPosition(365.0f, 0.0f);
                    bossLabel.setFillColor(sf::Color(90, 48, 65));
                    window.draw(bossLabel);
                }
            }

            const std::string attackHint = hasKatana
                ? "Attack J/X" : "Touch sword to unlock J/X";
            std::string title = "Vanilla Runner Arcade | Level " + std::to_string(level) + "/15 | Items " +
                std::to_string(itemsCollected) + "/4 | Score " + std::to_string(score) +
                " | Move A/D or arrows | Jump Space | " + attackHint +
                " | Click/F throws | Potions: " + std::to_string(potionAmmo);
            if (bossActive && bossHealth > 0) {
                title += " | Boss " + std::to_string(bossHealth) + "/8";
            }
            if (gameOver) {
                title = "Game over | Score " + std::to_string(score) + " | Press R to restart";
            } else if (gameWon) {
                title = "You cleared all 15 levels! | Score " + std::to_string(score) +
                    " | Press R to play again";
            } else if (bonusMode) {
                title = "BONUS MAZE | Treats " + std::to_string(bonusItemsCollected) +
                    "/12 | Potions " + std::to_string(potionAmmo) +
                    " | Move with arrows/WASD | F throws potion | Exit pipe skips 2 levels";
            } else if (guideNearby && guideTalking) {
                title = "Guide: collect four treats, then reach the marker. Space jumps; J attacks.";
            } else if (guideNearby) {
                title = "Vanilla Arcade | Press E to talk to your guide";
            }
            window.setTitle(title);
            window.display();
        }

        return 0;
    }
