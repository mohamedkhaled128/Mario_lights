// Lights Out - 2D OpenGL / GLUT university project
//
// Build examples:
//   MinGW with FreeGLUT: g++ -std=c++11 lights_out.cpp -o lights_out.exe -lfreeglut -lopengl32 -lglu32
//   MSVC: link against freeglut.lib, opengl32.lib, and glu32.lib.
//
// The game uses a 2D orthographic projection. The puzzle rules are kept in
// small functions, and the rendering code is separate from the game logic.

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX // Keep windows.h macros from breaking std::min and std::max.
#endif
#include <windows.h> // Some Windows GLUT installations expect this first.
#include <mmsystem.h> // PlaySoundA plays the generated PCM buffer asynchronously.
#pragma comment(lib, "winmm.lib")
#endif

#include <GL/glut.h>
#include <GL/glu.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <string>
#include <vector>

const int MAX_GRID = 6;
const int UNDO_LIMIT = 20;
const int WINDOW_START_WIDTH = 1000;
const int WINDOW_START_HEIGHT = 760;
const char* BEST_SCORE_FILE = "lights_out_best.txt";

#ifdef _WIN32
const int POLLED_SHORTCUT_COUNT = 18;
const int polledVirtualKeys[POLLED_SHORTCUT_COUNT] = {
    'R', 'H', 'U', 'P', 'N', 'M', 'S', 'V', 'Q', 'E', 'T', 'G',
    '1', '2', '3',
    VK_RETURN, VK_SPACE, VK_ESCAPE
};
bool polledKeyWasDown[POLLED_SHORTCUT_COUNT] = {};
bool shortcutHandled[256] = {};
bool processingPolledShortcut = false;
#endif

enum SoundType {
    SOUND_TILE_PRESS,
    SOUND_HINT,
    SOUND_UNDO,
    SOUND_COURSE_CLEAR,
    SOUND_MENU,
    SOUND_COUNT
};

struct SoundNote {
    float frequency;
    int durationMs;
};

struct BgmNote {
    int pitch;
    int durationMs;
};

bool soundEnabled = true;
#ifdef _WIN32
const int SOUND_SAMPLE_RATE = 22050;
std::vector<unsigned char> soundBuffers[SOUND_COUNT];
HMIDIOUT bgmMidiOut = NULL;
int bgmNoteIndex = 0;
int bgmCurrentPitch = -1;
int bgmElapsedMs = 0;
bool bgmNoteIsOn = false;
#endif

struct UndoRecord {
    bool board[MAX_GRID][MAX_GRID];
    bool solutionMask[MAX_GRID][MAX_GRID];
    int moveCount;
    int hintsRemaining;
};

enum ScreenState {
    SCREEN_MENU,
    SCREEN_PLAYING,
    SCREEN_PAUSED,
    SCREEN_WON
};

// The first row is the top row. Only cells inside gridSize are active.
bool board[MAX_GRID][MAX_GRID] = {};
bool startingBoard[MAX_GRID][MAX_GRID] = {};
bool solutionMask[MAX_GRID][MAX_GRID] = {};
bool startingSolutionMask[MAX_GRID][MAX_GRID] = {};
float pressAnimation[MAX_GRID][MAX_GRID] = {};

UndoRecord undoStack[UNDO_LIMIT];
int undoCount = 0;

int gridSize = 4;
int levelNumber = 1;
int moveCount = 0;
int parMoves = 0;
int elapsedSeconds = 0;
int bestScore = 0;
int currentScore = 0;
int currentStars = 0;
int timerRemainderMs = 0;
int windowWidth = WINDOW_START_WIDTH;
int windowHeight = WINDOW_START_HEIGHT;
int cursorRow = 0;
int cursorCol = 0;
int hintRow = -1;
int hintCol = -1;
int hintsRemaining = 3;
int hoverRow = -1;
int hoverCol = -1;
int uiBlinkMs = 0;
float coinSpinPhase = 0.0f;

bool diagonalMode = false;
bool is3DMode = false;
bool promptBlink = true;
bool puzzleGenerated = false;
ScreenState screenState = SCREEN_MENU;

float cameraOrbitDegrees = 0.0f;
float cameraTiltHeight = 10.0f;
const float THREE_D_CELL_SIZE = 1.25f;
const float THREE_D_CAMERA_DISTANCE = 13.8f;

// The 3D matrices are saved before the HUD switches back to orthographic
// coordinates, so mouse rays can use the exact camera that drew the board.
GLdouble pickModelView[16] = {};
GLdouble pickProjection[16] = {};
GLint pickViewport[4] = {};
bool pickMatricesReady = false;

// These values are calculated by DrawBoard and reused by the mouse handler.
// The board uses the same geometry for drawing and hit-testing.
float boardLeft = 0.0f;
float boardBottom = 0.0f;
float cellSize = 0.0f;

void InitializeGame();
void InitializeSoundBuffers();
void InitializeBackgroundMusic();
void UpdateBackgroundMusic(int elapsedMs);
void StopBackgroundMusic();
void PlayMarioSound(SoundType type);
void GeneratePuzzle();
void ApplyPress(int row, int col, bool countMove);
bool CheckWin();
void SaveUndo();
void UndoMove();
void ShowHint();
void OnMouseClick(int button, int state, int x, int y);
void OnKeyboard(unsigned char key, int x, int y);
void OnSpecialKey(int key, int x, int y);
void OnTimer(int value);
void OnDisplay();
void DrawBoard();
void DrawTile(int row, int col);
void DrawBoard3D();
void DrawTile3D(int row, int col);
void Draw3DScene();
void DrawSolidBox(float red, float green, float blue,
    float x, float y, float z, float width, float height, float depth);
bool ScreenToBoardCell(int mouseX, int mouseY, int& row, int& col);
void Setup3DView();
void DrawHUD();
void DrawScenery();

#ifdef _WIN32
void AppendText(std::vector<unsigned char>& bytes, const char* text) {
    while (*text != '\0') {
        bytes.push_back(static_cast<unsigned char>(*text));
        ++text;
    }
}

void AppendWord16(std::vector<unsigned char>& bytes, unsigned int value) {
    bytes.push_back(static_cast<unsigned char>(value & 0xFF));
    bytes.push_back(static_cast<unsigned char>((value >> 8) & 0xFF));
}

void AppendWord32(std::vector<unsigned char>& bytes, unsigned int value) {
    bytes.push_back(static_cast<unsigned char>(value & 0xFF));
    bytes.push_back(static_cast<unsigned char>((value >> 8) & 0xFF));
    bytes.push_back(static_cast<unsigned char>((value >> 16) & 0xFF));
    bytes.push_back(static_cast<unsigned char>((value >> 24) & 0xFF));
}

void AddSquareWaveNote(std::vector<unsigned char>& samples,
    float frequency, int durationMs) {
    const int sampleCount = SOUND_SAMPLE_RATE * durationMs / 1000;
    const int attackSamples = SOUND_SAMPLE_RATE * 4 / 1000;
    const int releaseSamples = SOUND_SAMPLE_RATE * 14 / 1000;
    const float amplitude = 58.0f; // Centered at 128 for unsigned 8-bit PCM.

    for (int i = 0; i < sampleCount; ++i) {
        float phase = std::fmod(
            static_cast<float>(i) * frequency / SOUND_SAMPLE_RATE, 1.0f);
        float envelope = 1.0f;
        if (i < attackSamples) {
            envelope = static_cast<float>(i) / attackSamples;
        }
        int samplesLeft = sampleCount - i;
        if (samplesLeft < releaseSamples) {
            envelope = std::min(envelope,
                static_cast<float>(samplesLeft) / releaseSamples);
        }

        float squareWave = phase < 0.5f ? 1.0f : -1.0f;
        int sample = static_cast<int>(128.0f +
            squareWave * amplitude * envelope);
        sample = std::max(0, std::min(255, sample));
        samples.push_back(static_cast<unsigned char>(sample));
    }

    // A short zero-amplitude gap makes each note in a tune distinct.
    int gapSamples = SOUND_SAMPLE_RATE * 12 / 1000;
    for (int i = 0; i < gapSamples; ++i) {
        samples.push_back(128);
    }
}

void BuildWaveBuffer(std::vector<unsigned char>& wave,
    const SoundNote* notes, int noteCount) {
    std::vector<unsigned char> pcmSamples;
    for (int i = 0; i < noteCount; ++i) {
        AddSquareWaveNote(pcmSamples, notes[i].frequency, notes[i].durationMs);
    }

    // A WAV file in memory is just a 44-byte PCM header followed by samples.
    // PlaySoundA reads this header directly; no external audio file is needed.
    wave.clear();
    wave.reserve(44 + pcmSamples.size());
    AppendText(wave, "RIFF");
    AppendWord32(wave, static_cast<unsigned int>(36 + pcmSamples.size()));
    AppendText(wave, "WAVE");
    AppendText(wave, "fmt ");
    AppendWord32(wave, 16); // Size of the standard PCM format section.
    AppendWord16(wave, 1);  // PCM encoding.
    AppendWord16(wave, 1);  // One audio channel (mono).
    AppendWord32(wave, SOUND_SAMPLE_RATE);
    AppendWord32(wave, SOUND_SAMPLE_RATE); // 8-bit mono: one byte per sample.
    AppendWord16(wave, 1);  // Block alignment: one byte.
    AppendWord16(wave, 8);  // 8-bit unsigned samples.
    AppendText(wave, "data");
    AppendWord32(wave, static_cast<unsigned int>(pcmSamples.size()));
    wave.insert(wave.end(), pcmSamples.begin(), pcmSamples.end());
}
#endif

void InitializeSoundBuffers() {
#ifdef _WIN32
    // Each effect is kept in its own permanent memory buffer because Windows
    // may continue reading an SND_ASYNC buffer after this function returns.
    const SoundNote tileNotes[] = { { 987.77f, 85 }, { 1318.51f, 180 } };
    const SoundNote hintNotes[] = {
        { 523.25f, 75 }, { 659.25f, 75 }, { 783.99f, 85 },
        { 1046.50f, 100 }, { 1318.51f, 150 }
    };
    const SoundNote undoNotes[] = {
        { 783.99f, 85 }, { 659.25f, 85 }, { 523.25f, 85 }, { 392.00f, 130 }
    };
    // Original rising 8-bit victory phrase with a Mario-era arcade feel.
    const SoundNote clearNotes[] = {
        { 523.25f, 100 }, { 659.25f, 100 }, { 783.99f, 130 },
        { 1046.50f, 180 }, { 783.99f, 90 }, { 1046.50f, 90 },
        { 1318.51f, 150 }, { 1567.98f, 240 }, { 1318.51f, 100 },
        { 1567.98f, 100 }, { 2093.00f, 320 }
    };
    const SoundNote menuNotes[] = {
        { 392.00f, 75 }, { 523.25f, 75 }, { 659.25f, 100 }, { 783.99f, 130 }
    };

    BuildWaveBuffer(soundBuffers[SOUND_TILE_PRESS], tileNotes, 2);
    BuildWaveBuffer(soundBuffers[SOUND_HINT], hintNotes, 5);
    BuildWaveBuffer(soundBuffers[SOUND_UNDO], undoNotes, 4);
    BuildWaveBuffer(soundBuffers[SOUND_COURSE_CLEAR], clearNotes, 11);
    BuildWaveBuffer(soundBuffers[SOUND_MENU], menuNotes, 4);
#endif
}

void PlayMarioSound(SoundType type) {
#ifdef _WIN32
    if (!soundEnabled || type < 0 || type >= SOUND_COUNT ||
        soundBuffers[type].empty()) {
        return;
    }

    // SND_ASYNC returns immediately, so OpenGL's timer and drawing callbacks
    // keep running while Windows plays the generated wave buffer.
    PlaySoundA(reinterpret_cast<LPCSTR>(soundBuffers[type].data()), NULL,
        SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#else
    (void)type;
#endif
}

void SetSoundEnabled(bool enabled) {
    soundEnabled = enabled;
#ifdef _WIN32
    if (!soundEnabled) {
        PlaySoundA(NULL, NULL, 0); // Stop a sound already playing when muted.
        StopBackgroundMusic();
    }
    else {
        PlayMarioSound(SOUND_MENU); // Audible confirmation when sound is on.
    }
#endif
}

#ifdef _WIN32
void SendMidiMessage(unsigned char status, unsigned char data1,
    unsigned char data2) {
    if (bgmMidiOut == NULL) {
        return;
    }
    DWORD packedMessage = static_cast<DWORD>(status) |
        (static_cast<DWORD>(data1) << 8) |
        (static_cast<DWORD>(data2) << 16);
    midiOutShortMsg(bgmMidiOut, packedMessage);
}

const BgmNote* GetBgmNotes(int& noteCount) {
    // This is an original retro melody, not a transcription of a commercial
    // game soundtrack. Durations are milliseconds; pitches are MIDI numbers.
    static const BgmNote notes[] = {
        // Short intro phrase.
        { 72, 150 }, { 76, 150 }, { 79, 150 }, { 84, 240 },
        { 79, 150 }, { 76, 150 }, { 72, 180 }, { 74, 150 },
        // Main phrase repeats as a gentle, continuous loop.
        { 76, 150 }, { 79, 180 }, { 76, 150 }, { 74, 150 },
        { 72, 240 }, { 67, 180 }, { 72, 180 }, { 76, 240 },
        { 79, 150 }, { 81, 150 }, { 79, 150 }, { 76, 180 },
        { 74, 150 }, { 76, 150 }, { 72, 300 }, { 67, 180 },
        { 72, 180 }, { 76, 180 }, { 79, 240 }, { 76, 150 },
        { 74, 150 }, { 72, 300 }
    };
    noteCount = static_cast<int>(sizeof(notes) / sizeof(notes[0]));
    return notes;
}

void StopCurrentBgmNote() {
    if (bgmMidiOut != NULL && bgmNoteIsOn && bgmCurrentPitch >= 0) {
        SendMidiMessage(0x80, static_cast<unsigned char>(bgmCurrentPitch), 0);
    }
    bgmNoteIsOn = false;
    bgmCurrentPitch = -1;
}

void StartCurrentBgmNote() {
    int noteCount = 0;
    const BgmNote* notes = GetBgmNotes(noteCount);
    bgmCurrentPitch = notes[bgmNoteIndex % noteCount].pitch;
    // Channel zero, moderate velocity; the channel's volume is set lower too.
    SendMidiMessage(0x90, static_cast<unsigned char>(bgmCurrentPitch), 48);
    bgmNoteIsOn = true;
}
#endif

void InitializeBackgroundMusic() {
#ifdef _WIN32
    if (midiOutOpen(&bgmMidiOut, MIDI_MAPPER, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        bgmMidiOut = NULL; // Continue silently if this PC has no MIDI device.
        return;
    }

    // General MIDI program 11 is Marimba (instrument 12 in 1-based lists).
    SendMidiMessage(0xC0, 11, 0);
    // Controller 7 is channel volume, from 0 to 127. Keep music soft under SFX.
    SendMidiMessage(0xB0, 7, 40);
#endif
}

void StopBackgroundMusic() {
#ifdef _WIN32
    bool hadActiveNote = bgmNoteIsOn;
    StopCurrentBgmNote();
    // All Notes Off prevents a lingering synth voice when pausing or muting.
    if (hadActiveNote) {
        SendMidiMessage(0xB0, 0x7B, 0);
    }
    bgmElapsedMs = 0;
#endif
}

void UpdateBackgroundMusic(int elapsedMs) {
#ifdef _WIN32
    bool musicScreen = screenState == SCREEN_MENU || screenState == SCREEN_PLAYING;
    if (!soundEnabled || !musicScreen || bgmMidiOut == NULL) {
        StopBackgroundMusic();
        return;
    }

    int noteCount = 0;
    const BgmNote* notes = GetBgmNotes(noteCount);
    if (!bgmNoteIsOn) {
        StartCurrentBgmNote();
    }

    bgmElapsedMs += elapsedMs;
    while (bgmElapsedMs >= notes[bgmNoteIndex].durationMs) {
        bgmElapsedMs -= notes[bgmNoteIndex].durationMs;
        StopCurrentBgmNote();
        bgmNoteIndex = (bgmNoteIndex + 1) % noteCount;
        StartCurrentBgmNote();
    }
#else
    (void)elapsedMs;
#endif
}

void ShutdownAudio() {
#ifdef _WIN32
    PlaySoundA(NULL, NULL, 0);
    StopBackgroundMusic();
    if (bgmMidiOut != NULL) {
        midiOutReset(bgmMidiOut);
        midiOutClose(bgmMidiOut);
        bgmMidiOut = NULL;
    }
#endif
}

void SetColor(float red, float green, float blue) {
    glColor3f(red, green, blue);
}

void DrawRectangle(float left, float bottom, float width, float height) {
    glBegin(GL_QUADS);
    glVertex2f(left, bottom);
    glVertex2f(left + width, bottom);
    glVertex2f(left + width, bottom + height);
    glVertex2f(left, bottom + height);
    glEnd();
}

void DrawText(float x, float y, const std::string& text,
    void* font = GLUT_BITMAP_HELVETICA_18) {
    glRasterPos2f(x, y);
    for (std::string::const_iterator it = text.begin(); it != text.end(); ++it) {
        glutBitmapCharacter(font, static_cast<unsigned char>(*it));
    }
}

void DrawCenteredText(float centerX, float y, const std::string& text,
    void* font = GLUT_BITMAP_HELVETICA_18) {
    int pixelWidth = 0;
    for (std::string::const_iterator it = text.begin(); it != text.end(); ++it) {
        pixelWidth += glutBitmapWidth(font, static_cast<unsigned char>(*it));
    }
    DrawText(centerX - pixelWidth * 0.5f, y, text, font);
}

int CountMaskPresses() {
    int count = 0;
    for (int row = 0; row < gridSize; ++row) {
        for (int col = 0; col < gridSize; ++col) {
            if (solutionMask[row][col]) {
                ++count;
            }
        }
    }
    return count;
}

void ClearUndoStack() {
    undoCount = 0;
}

void CopyCurrentStateTo(UndoRecord& record) {
    for (int row = 0; row < MAX_GRID; ++row) {
        for (int col = 0; col < MAX_GRID; ++col) {
            record.board[row][col] = board[row][col];
            record.solutionMask[row][col] = solutionMask[row][col];
        }
    }
    record.moveCount = moveCount;
    record.hintsRemaining = hintsRemaining;
}

void RestoreState(const UndoRecord& record) {
    for (int row = 0; row < MAX_GRID; ++row) {
        for (int col = 0; col < MAX_GRID; ++col) {
            board[row][col] = record.board[row][col];
            solutionMask[row][col] = record.solutionMask[row][col];
            pressAnimation[row][col] = 0.0f;
        }
    }
    moveCount = record.moveCount;
    hintsRemaining = record.hintsRemaining;
    hintRow = -1;
    hintCol = -1;
}

void SaveBestScore() {
    std::ofstream file(BEST_SCORE_FILE);
    if (file) {
        file << bestScore << '\n';
    }
}

void LoadBestScore() {
    std::ifstream file(BEST_SCORE_FILE);
    if (file) {
        file >> bestScore;
        if (!file) {
            bestScore = 0;
        }
    }
}

void InitializeGame() {
    std::srand(static_cast<unsigned int>(std::time(NULL)));
    LoadBestScore();
    GeneratePuzzle();
}

void GeneratePuzzle() {
    // Save the previous start layout before clearing the arrays. N always
    // creates a different board when the grid size stays the same.
    bool previousBoard[MAX_GRID][MAX_GRID] = {};
    bool hadPreviousPuzzle = puzzleGenerated;
    int previousGridSize = gridSize;
    for (int row = 0; row < MAX_GRID; ++row) {
        for (int col = 0; col < MAX_GRID; ++col) {
            previousBoard[row][col] = startingBoard[row][col];
        }
    }

    // Begin with every light off. Each random press applies the same rules as
    // a real move, so replaying that press list always returns to all-off.
    for (int row = 0; row < MAX_GRID; ++row) {
        for (int col = 0; col < MAX_GRID; ++col) {
            board[row][col] = false;
            solutionMask[row][col] = false;
            startingBoard[row][col] = false;
            startingSolutionMask[row][col] = false;
            pressAnimation[row][col] = 0.0f;
        }
    }

    moveCount = 0;
    elapsedSeconds = 0;
    timerRemainderMs = 0;
    cursorRow = 0;
    cursorCol = 0;
    hintRow = -1;
    hintCol = -1;
    hintsRemaining = 3;
    hoverRow = -1;
    hoverCol = -1;
    ClearUndoStack();

    // More cells and higher levels use a longer scramble. If random presses
    // cancel one another too much, continue until the puzzle is non-trivial.
    int minimumSolutionLength = std::max(2, gridSize / 2);
    int attempts = 0;
    bool sameAsPrevious = false;
    do {
        for (int row = 0; row < MAX_GRID; ++row) {
            for (int col = 0; col < MAX_GRID; ++col) {
                board[row][col] = false;
                solutionMask[row][col] = false;
            }
        }

        int scramblePresses = gridSize * gridSize + levelNumber * 2;
        for (int i = 0; i < scramblePresses; ++i) {
            int row = std::rand() % gridSize;
            int col = std::rand() % gridSize;
            ApplyPress(row, col, false);
        }
        ++attempts;
        sameAsPrevious = false;
        if (hadPreviousPuzzle && previousGridSize == gridSize) {
            sameAsPrevious = true;
            for (int row = 0; row < gridSize; ++row) {
                for (int col = 0; col < gridSize; ++col) {
                    if (board[row][col] != previousBoard[row][col]) {
                        sameAsPrevious = false;
                    }
                }
            }
        }
    } while ((CountMaskPresses() < minimumSolutionLength || CheckWin() || sameAsPrevious) &&
             attempts < 100);

    // The random retry loop is normally enough. This deterministic fallback
    // guarantees a non-solved board that differs from the previous one.
    if (CheckWin() || sameAsPrevious) {
        bool foundDifferentBoard = false;
        for (int row = 0; row < gridSize && !foundDifferentBoard; ++row) {
            for (int col = 0; col < gridSize && !foundDifferentBoard; ++col) {
                for (int clearRow = 0; clearRow < MAX_GRID; ++clearRow) {
                    for (int clearCol = 0; clearCol < MAX_GRID; ++clearCol) {
                        board[clearRow][clearCol] = false;
                        solutionMask[clearRow][clearCol] = false;
                    }
                }
                ApplyPress(row, col, false);
                bool equalsPrevious = hadPreviousPuzzle && previousGridSize == gridSize;
                if (equalsPrevious) {
                    for (int compareRow = 0; compareRow < gridSize; ++compareRow) {
                        for (int compareCol = 0; compareCol < gridSize; ++compareCol) {
                            if (board[compareRow][compareCol] != previousBoard[compareRow][compareCol]) {
                                equalsPrevious = false;
                            }
                        }
                    }
                }
                if (!CheckWin() && !equalsPrevious) {
                    foundDifferentBoard = true;
                }
            }
        }
    }

    // The parity mask is a valid solution even when some presses canceled.
    parMoves = std::max(1, CountMaskPresses());
    for (int row = 0; row < MAX_GRID; ++row) {
        for (int col = 0; col < MAX_GRID; ++col) {
            startingBoard[row][col] = board[row][col];
            startingSolutionMask[row][col] = solutionMask[row][col];
        }
    }
    puzzleGenerated = true;
}

void ApplyPress(int row, int col, bool countMove) {
    if (row < 0 || row >= gridSize || col < 0 || col >= gridSize) {
        return;
    }

    // A press flips its own entry in the solution mask. Since every press is
    // its own inverse, this keeps a known path from the current board to zero.
    solutionMask[row][col] = !solutionMask[row][col];

    // The selected tile always changes.
    board[row][col] = !board[row][col];
    if (countMove) {
        pressAnimation[row][col] = 1.0f;
        PlayMarioSound(SOUND_TILE_PRESS);
    }

    // Standard mode toggles orthogonal neighbors. Diagonal mode also toggles
    // the four diagonals. Out-of-board neighbors are ignored.
    const int rowOffset[8] = { -1, 1, 0, 0, -1, -1, 1, 1 };
    const int colOffset[8] = { 0, 0, -1, 1, -1, 1, -1, 1 };
    int neighborCount = diagonalMode ? 8 : 4;
    for (int i = 0; i < neighborCount; ++i) {
        int neighborRow = row + rowOffset[i];
        int neighborCol = col + colOffset[i];
        if (neighborRow >= 0 && neighborRow < gridSize &&
            neighborCol >= 0 && neighborCol < gridSize) {
            board[neighborRow][neighborCol] = !board[neighborRow][neighborCol];
            if (countMove) {
                pressAnimation[neighborRow][neighborCol] = 1.0f;
            }
        }
    }

    if (countMove) {
        ++moveCount;
    }
}

bool CheckWin() {
    for (int row = 0; row < gridSize; ++row) {
        for (int col = 0; col < gridSize; ++col) {
            if (board[row][col]) {
                return false;
            }
        }
    }
    return true;
}

void SaveUndo() {
    if (undoCount == UNDO_LIMIT) {
        // Keep the newest 20 moves by discarding the oldest record.
        for (int i = 1; i < UNDO_LIMIT; ++i) {
            undoStack[i - 1] = undoStack[i];
        }
        undoCount = UNDO_LIMIT - 1;
    }
    CopyCurrentStateTo(undoStack[undoCount]);
    ++undoCount;
}

void UndoMove() {
    if ((screenState != SCREEN_PLAYING && screenState != SCREEN_WON) || undoCount == 0) {
        return;
    }
    --undoCount;
    RestoreState(undoStack[undoCount]);
    screenState = SCREEN_PLAYING;
    PlayMarioSound(SOUND_UNDO);
    glutPostRedisplay();
}

void ShowHint() {
    if (screenState != SCREEN_PLAYING || hintsRemaining <= 0) {
        return;
    }

    hintRow = -1;
    hintCol = -1;
    int fallbackRow = -1;
    int fallbackCol = -1;

    // Prefer a remaining solution press that will visibly change at least one
    // currently lit cell. Such a press exists whenever the board is not solved.
    for (int row = 0; row < gridSize && hintRow < 0; ++row) {
        for (int col = 0; col < gridSize && hintRow < 0; ++col) {
            if (!solutionMask[row][col]) {
                continue;
            }
            if (fallbackRow < 0) {
                fallbackRow = row;
                fallbackCol = col;
            }
            bool affectsLitCell = board[row][col];
            const int rowOffset[8] = { -1, 1, 0, 0, -1, -1, 1, 1 };
            const int colOffset[8] = { 0, 0, -1, 1, -1, 1, -1, 1 };
            int neighborCount = diagonalMode ? 8 : 4;
            for (int i = 0; i < neighborCount; ++i) {
                int neighborRow = row + rowOffset[i];
                int neighborCol = col + colOffset[i];
                if (neighborRow >= 0 && neighborRow < gridSize &&
                    neighborCol >= 0 && neighborCol < gridSize &&
                    board[neighborRow][neighborCol]) {
                    affectsLitCell = true;
                }
            }
            if (affectsLitCell) {
                hintRow = row;
                hintCol = col;
            }
        }
    }
    // Every set mask cell belongs to a valid solution. Use one as a fallback
    // if none of them touches a currently lit tile directly.
    if (hintRow < 0 && fallbackRow >= 0) {
        hintRow = fallbackRow;
        hintCol = fallbackCol;
    }
    if (hintRow >= 0) {
        --hintsRemaining;
        PlayMarioSound(SOUND_HINT);
    } else {
        hintRow = -1;
        hintCol = -1;
    }
}

int CalculateStars() {
    if (moveCount <= parMoves) {
        return 3;
    }
    if (moveCount <= parMoves + (parMoves + 1) / 2) {
        return 2;
    }
    return 1;
}

void FinishPuzzle() {
    currentStars = CalculateStars();
    currentScore = std::max(0, 1000 - moveCount * 20 - elapsedSeconds * 2);
    if (currentScore > bestScore) {
        bestScore = currentScore;
        SaveBestScore();
    }
    screenState = SCREEN_WON;
    StopBackgroundMusic();
    PlayMarioSound(SOUND_COURSE_CLEAR);
}

void StartNewPuzzle() {
    PlayMarioSound(SOUND_MENU);
    GeneratePuzzle();
    screenState = SCREEN_PLAYING;
}

void RestartPuzzle() {
    for (int row = 0; row < MAX_GRID; ++row) {
        for (int col = 0; col < MAX_GRID; ++col) {
            board[row][col] = startingBoard[row][col];
            solutionMask[row][col] = startingSolutionMask[row][col];
            pressAnimation[row][col] = 0.0f;
        }
    }
    moveCount = 0;
    elapsedSeconds = 0;
    timerRemainderMs = 0;
    hintRow = -1;
    hintCol = -1;
    hintsRemaining = 3;
    ClearUndoStack();
    screenState = SCREEN_PLAYING;
    glutPostRedisplay();
}

void BeginNextLevel() {
    if (gridSize < MAX_GRID) {
        ++gridSize;
    }
    else {
        gridSize = 4;
        ++levelNumber;
    }
    StartNewPuzzle();
}

bool ScreenToBoardCell(int mouseX, int mouseY, int& row, int& col) {
    if (!is3DMode) {
        // In 2D, pixels map directly to the orthographic board rectangle.
        float mouseYGL = static_cast<float>(windowHeight - mouseY);
        float relativeX = static_cast<float>(mouseX) - boardLeft;
        float relativeY = mouseYGL - boardBottom;
        float boardSide = cellSize * gridSize;
        if (cellSize <= 0.0f || relativeX < 0.0f || relativeY < 0.0f ||
            relativeX >= boardSide || relativeY >= boardSide) {
            return false;
        }
        col = static_cast<int>(relativeX / cellSize);
        int rowFromBottom = static_cast<int>(relativeY / cellSize);
        row = gridSize - 1 - rowFromBottom;
        return true;
    }

    if (!pickMatricesReady) {
        return false;
    }

    // gluUnProject converts the screen point at depth 0 (near clip plane) and
    // depth 1 (far clip plane) back into two points in 3D world coordinates.
    GLdouble nearX, nearY, nearZ;
    GLdouble farX, farY, farZ;
    GLdouble windowY = static_cast<GLdouble>(pickViewport[3] - mouseY);
    if (gluUnProject(static_cast<GLdouble>(mouseX), windowY, 0.0,
            pickModelView, pickProjection, pickViewport,
            &nearX, &nearY, &nearZ) != GL_TRUE ||
        gluUnProject(static_cast<GLdouble>(mouseX), windowY, 1.0,
            pickModelView, pickProjection, pickViewport,
            &farX, &farY, &farZ) != GL_TRUE) {
        return false;
    }

    // The line from near to far is the mouse ray. Intersect it with Y=0,
    // which is the board's horizontal tile plane, then map world X/Z to cells.
    GLdouble rayX = farX - nearX;
    GLdouble rayY = farY - nearY;
    GLdouble rayZ = farZ - nearZ;
    if (std::fabs(rayY) < 0.000001) {
        return false; // A ray parallel to the board plane has no intersection.
    }
    GLdouble distance = -nearY / rayY;
    if (distance < 0.0 || distance > 1.0) {
        return false; // The board is behind the eye or beyond the far plane.
    }
    float hitX = static_cast<float>(nearX + distance * rayX);
    float hitZ = static_cast<float>(nearZ + distance * rayZ);
    float boardSide = THREE_D_CELL_SIZE * gridSize;
    float left = -boardSide * 0.5f;
    float back = boardSide * 0.5f;
    if (hitX < left || hitX >= -left || hitZ > back || hitZ <= -back) {
        return false;
    }

    col = static_cast<int>((hitX - left) / THREE_D_CELL_SIZE);
    row = static_cast<int>((back - hitZ) / THREE_D_CELL_SIZE);
    return row >= 0 && row < gridSize && col >= 0 && col < gridSize;
}

void OnMouseClick(int button, int state, int x, int y) {
    if (button != GLUT_LEFT_BUTTON || state != GLUT_DOWN) {
        return;
    }

    if (screenState == SCREEN_MENU) {
        StartNewPuzzle();
        return;
    }
    if (screenState == SCREEN_WON) {
        BeginNextLevel();
        return;
    }
    if (screenState != SCREEN_PLAYING) {
        return;
    }

    int row = -1;
    int col = -1;
    if (!ScreenToBoardCell(x, y, row, col)) {
        return;
    }

    SaveUndo();
    ApplyPress(row, col, true);
    hintRow = -1;
    hintCol = -1;
    if (CheckWin()) {
        FinishPuzzle();
    }
}

int ShortcutVirtualKey(unsigned char key) {
    if (key >= 'a' && key <= 'z') {
        return key - 'a' + 'A';
    }
    if (key >= 'A' && key <= 'Z') {
        return key;
    }
    if (key >= '1' && key <= '3') {
        return key;
    }
    if (key == 13) return VK_RETURN;
    if (key == ' ') return VK_SPACE;
    if (key == 27) return VK_ESCAPE;
    return 0;
}

unsigned char CharacterForVirtualKey(int virtualKey) {
    if (virtualKey >= 'A' && virtualKey <= 'Z') {
        return static_cast<unsigned char>(virtualKey - 'A' + 'a');
    }
    if (virtualKey >= '1' && virtualKey <= '3') {
        return static_cast<unsigned char>(virtualKey);
    }
    if (virtualKey == VK_RETURN) return 13;
    if (virtualKey == VK_SPACE) return ' ';
    if (virtualKey == VK_ESCAPE) return 27;
    return 0;
}

void OnKeyboard(unsigned char key, int, int) {
#ifdef _WIN32
    // GLUT may deliver a non-ASCII character under an Arabic layout. When the
    // normal callback does recognize a shortcut, latch it so the timer poll
    // cannot execute the same physical key press a second time.
    if (!processingPolledShortcut) {
        int virtualKey = ShortcutVirtualKey(key);
        if (virtualKey != 0) {
            if (shortcutHandled[virtualKey]) {
                return;
            }
            shortcutHandled[virtualKey] = true;
        }
    }
#endif

    if (key == 's' || key == 'S') {
        SetSoundEnabled(!soundEnabled);
        glutPostRedisplay();
        return;
    }

    if (key == 'v' || key == 'V') {
        is3DMode = !is3DMode;
        hoverRow = -1;
        hoverCol = -1;
        pickMatricesReady = false; // Rebuilt during the next 3D display pass.
        glutPostRedisplay();
        return;
    }

    if (is3DMode && (key == 'q' || key == 'Q' || key == 'e' || key == 'E' ||
        key == 't' || key == 'T' || key == 'g' || key == 'G')) {
        if (key == 'q' || key == 'Q') cameraOrbitDegrees -= 6.0f;
        if (key == 'e' || key == 'E') cameraOrbitDegrees += 6.0f;
        if (key == 't' || key == 'T') cameraTiltHeight += 0.5f;
        if (key == 'g' || key == 'G') cameraTiltHeight -= 0.5f;
        cameraTiltHeight = std::max(4.0f, std::min(14.0f, cameraTiltHeight));
        glutPostRedisplay();
        return;
    }

    if (key == 27) { // Escape
        screenState = SCREEN_MENU;
        glutPostRedisplay();
        return;
    }

    // Keep the letter shortcuts independent of the drawing code and accept
    // both cases explicitly, as GLUT passes the actual typed character.
    if (key == 'm' || key == 'M' || key == 'd' || key == 'D') {
        diagonalMode = !diagonalMode;
        if (screenState != SCREEN_MENU) {
            // A rules change needs a fresh puzzle so its hint mask remains valid.
            StartNewPuzzle();
        }
        else {
            PlayMarioSound(SOUND_MENU);
        }
        glutPostRedisplay();
        return;
    }
    if (key == 'n' || key == 'N') {
        StartNewPuzzle();
        glutPostRedisplay();
        return;
    }
    if (key == 'r' || key == 'R') {
        if (screenState == SCREEN_MENU) {
            StartNewPuzzle();
        }
        else {
            RestartPuzzle();
        }
        glutPostRedisplay();
        return;
    }
    if (key == 'u' || key == 'U') {
        UndoMove();
        glutPostRedisplay();
        return;
    }
    if (key == 'h' || key == 'H') {
        ShowHint();
        glutPostRedisplay();
        return;
    }
    if (key == 'p' || key == 'P') {
        if (screenState == SCREEN_PLAYING) {
            screenState = SCREEN_PAUSED;
        }
        else if (screenState == SCREEN_PAUSED) {
            screenState = SCREEN_PLAYING;
        }
        glutPostRedisplay();
        return;
    }

    if (screenState == SCREEN_MENU) {
        if (key == 13 || key == ' ') {
            StartNewPuzzle();
        }
        else if (key == '1') {
            diagonalMode = false;
            gridSize = 4;
            StartNewPuzzle();
        }
        else if (key == '2') {
            diagonalMode = true;
            gridSize = 4;
            StartNewPuzzle();
        }
        glutPostRedisplay();
        return;
    }

    if (screenState == SCREEN_WON) {
        if (key == 13 || key == ' ') {
            BeginNextLevel();
        }
        glutPostRedisplay();
        return;
    }

    if (screenState == SCREEN_PAUSED) {
        glutPostRedisplay();
        return;
    }

    if (key == ' ' || key == 13) {
        SaveUndo();
        ApplyPress(cursorRow, cursorCol, true);
        hintRow = -1;
        hintCol = -1;
        if (CheckWin()) {
            FinishPuzzle();
        }
    }
    else if (key >= '1' && key <= '3') {
        gridSize = 3 + (key - '0');
        StartNewPuzzle();
    }
    glutPostRedisplay();
}

#ifdef _WIN32
void PollKeyboardShortcuts() {
    for (int i = 0; i < POLLED_SHORTCUT_COUNT; ++i) {
        int virtualKey = polledVirtualKeys[i];
        bool isDown = (GetAsyncKeyState(virtualKey) & 0x8000) != 0;

        if (!isDown) {
            polledKeyWasDown[i] = false;
            shortcutHandled[virtualKey] = false;
            continue;
        }

        // Only the down edge triggers. Holding a shortcut or Windows key
        // repeat therefore produces exactly one game action.
        if (polledKeyWasDown[i]) {
            continue;
        }
        polledKeyWasDown[i] = true;

        if (shortcutHandled[virtualKey]) {
            continue;
        }
        shortcutHandled[virtualKey] = true;
        unsigned char key = CharacterForVirtualKey(virtualKey);
        if (key != 0) {
            processingPolledShortcut = true;
            OnKeyboard(key, 0, 0);
            processingPolledShortcut = false;
        }
    }
}
#endif

void OnSpecialKey(int key, int, int) {
    if (screenState != SCREEN_PLAYING) {
        return;
    }
    if (key == GLUT_KEY_UP && cursorRow > 0) {
        --cursorRow;
    }
    else if (key == GLUT_KEY_DOWN && cursorRow < gridSize - 1) {
        ++cursorRow;
    }
    else if (key == GLUT_KEY_LEFT && cursorCol > 0) {
        --cursorCol;
    }
    else if (key == GLUT_KEY_RIGHT && cursorCol < gridSize - 1) {
        ++cursorCol;
    }
    glutPostRedisplay();
}

void OnPassiveMouseMove(int x, int y) {
    if (screenState != SCREEN_PLAYING) {
        hoverRow = -1;
        hoverCol = -1;
        return;
    }

    int row = -1;
    int col = -1;
    if (!ScreenToBoardCell(x, y, row, col)) {
        hoverRow = -1;
        hoverCol = -1;
        return;
    }
    hoverRow = row;
    hoverCol = col;
    glutPostRedisplay();
}

void DrawEllipse(float centerX, float centerY, float radiusX, float radiusY) {
    // A polygon with many short edges makes a simple rounded hill or coin.
    glBegin(GL_POLYGON);
    for (int i = 0; i < 32; ++i) {
        float angle = static_cast<float>(i) * 6.2831853f / 32.0f;
        glVertex2f(centerX + std::cos(angle) * radiusX,
            centerY + std::sin(angle) * radiusY);
    }
    glEnd();
}

void DrawEllipseOutline(float centerX, float centerY, float radiusX, float radiusY) {
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < 32; ++i) {
        float angle = static_cast<float>(i) * 6.2831853f / 32.0f;
        glVertex2f(centerX + std::cos(angle) * radiusX,
            centerY + std::sin(angle) * radiusY);
    }
    glEnd();
}

void DrawCloud(float left, float bottom, float scale) {
    // The cloud is made from overlapping square puffs for a pixel-art edge.
    SetColor(0.78f, 0.88f, 1.0f);
    DrawRectangle(left + 18.0f * scale, bottom, 112.0f * scale, 25.0f * scale);
    DrawRectangle(left, bottom + 12.0f * scale, 55.0f * scale, 28.0f * scale);
    DrawRectangle(left + 96.0f * scale, bottom + 10.0f * scale, 56.0f * scale, 28.0f * scale);
    SetColor(1.0f, 1.0f, 1.0f);
    DrawRectangle(left + 18.0f * scale, bottom + 7.0f * scale, 112.0f * scale, 25.0f * scale);
    DrawRectangle(left + 17.0f * scale, bottom + 18.0f * scale, 48.0f * scale, 25.0f * scale);
    DrawRectangle(left + 58.0f * scale, bottom + 25.0f * scale, 50.0f * scale, 24.0f * scale);
    DrawRectangle(left + 100.0f * scale, bottom + 17.0f * scale, 43.0f * scale, 26.0f * scale);
}

void DrawHill(float centerX, float baseY, float radiusX, float radiusY,
    float green, float darkGreen) {
    SetColor(0.10f, 0.30f, 0.12f);
    DrawEllipse(centerX, baseY, radiusX + 4.0f, radiusY + 4.0f);
    SetColor(0.12f, green, 0.18f);
    DrawEllipse(centerX, baseY + 2.0f, radiusX, radiusY);
    glLineWidth(3.0f);
    SetColor(0.06f, darkGreen, 0.10f);
    DrawEllipseOutline(centerX, baseY + 2.0f, radiusX, radiusY);
    SetColor(0.30f, std::min(1.0f, green + 0.16f), 0.28f);
    DrawEllipse(centerX - radiusX * 0.18f, baseY + radiusY * 0.05f,
        radiusX * 0.48f, radiusY * 0.58f);
}

void DrawPipe(float left, float groundTop, float width, float height) {
    float capWidth = width + 24.0f;
    float capHeight = 34.0f;
    float bodyTop = groundTop + height;
    // Dark outline first, then green faces and two simple side-shading strips.
    SetColor(0.02f, 0.22f, 0.06f);
    DrawRectangle(left, groundTop, width, height);
    DrawRectangle(left - 12.0f, bodyTop - capHeight, capWidth, capHeight + 4.0f);
    SetColor(0.05f, 0.57f, 0.10f);
    DrawRectangle(left + 5.0f, groundTop + 2.0f, width - 10.0f, height - capHeight);
    DrawRectangle(left - 7.0f, bodyTop - capHeight + 5.0f,
        capWidth - 10.0f, capHeight - 6.0f);
    SetColor(0.28f, 0.78f, 0.20f);
    DrawRectangle(left + 10.0f, groundTop + 2.0f, 13.0f, height - capHeight);
    DrawRectangle(left - 3.0f, bodyTop - capHeight + 7.0f, 13.0f, capHeight - 10.0f);
    SetColor(0.02f, 0.34f, 0.07f);
    DrawRectangle(left + width - 17.0f, groundTop + 2.0f, 11.0f, height - capHeight);
    DrawRectangle(left + capWidth - 19.0f, bodyTop - capHeight + 7.0f,
        10.0f, capHeight - 10.0f);
    glLineWidth(3.0f);
    SetColor(0.02f, 0.20f, 0.05f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(left, groundTop);
    glVertex2f(left + width, groundTop);
    glVertex2f(left + width, bodyTop - capHeight + 2.0f);
    glVertex2f(left + capWidth - 12.0f, bodyTop - capHeight + 2.0f);
    glVertex2f(left + capWidth - 12.0f, bodyTop);
    glVertex2f(left - 12.0f, bodyTop);
    glVertex2f(left - 12.0f, bodyTop - capHeight + 2.0f);
    glVertex2f(left, bodyTop - capHeight + 2.0f);
    glEnd();
}

void DrawGround() {
    // The bottom strip is a repeating brown brick pattern with mortar lines.
    SetColor(0.45f, 0.20f, 0.08f);
    DrawRectangle(0.0f, 0.0f, static_cast<float>(windowWidth), 62.0f);
    SetColor(0.70f, 0.34f, 0.12f);
    for (int x = 0; x < windowWidth; x += 48) {
        DrawRectangle(static_cast<float>(x + 2), 4.0f, 44.0f, 23.0f);
        DrawRectangle(static_cast<float>(x - 20), 32.0f, 44.0f, 23.0f);
    }
    SetColor(0.29f, 0.12f, 0.05f);
    glLineWidth(2.0f);
    glBegin(GL_LINES);
    glVertex2f(0.0f, 30.0f); glVertex2f(static_cast<float>(windowWidth), 30.0f);
    for (int x = 0; x < windowWidth; x += 48) {
        glVertex2f(static_cast<float>(x), 4.0f);  glVertex2f(static_cast<float>(x), 27.0f);
        glVertex2f(static_cast<float>(x + 24), 32.0f); glVertex2f(static_cast<float>(x + 24), 55.0f);
    }
    glEnd();
    SetColor(0.94f, 0.66f, 0.25f);
    DrawRectangle(0.0f, 58.0f, static_cast<float>(windowWidth), 4.0f);
}

void DrawScenery() {
    // Clouds and hills sit behind the board; pipes rise from the brick ground.
    DrawCloud(windowWidth * 0.08f, windowHeight - 205.0f, 0.85f);
    DrawCloud(windowWidth * 0.70f, windowHeight - 175.0f, 0.95f);
    DrawCloud(windowWidth * 0.43f, windowHeight - 250.0f, 0.55f);

    DrawHill(-30.0f, 48.0f, 210.0f, 130.0f, 0.42f, 0.16f);
    DrawHill(windowWidth * 0.31f, 43.0f, 190.0f, 112.0f, 0.52f, 0.20f);
    DrawHill(windowWidth * 0.70f, 44.0f, 225.0f, 138.0f, 0.43f, 0.16f);
    DrawHill(windowWidth + 55.0f, 43.0f, 200.0f, 120.0f, 0.52f, 0.20f);

    DrawPipe(58.0f, 62.0f, 74.0f, 142.0f);
    DrawPipe(static_cast<float>(windowWidth) - 132.0f, 62.0f, 74.0f, 174.0f);
    DrawGround();
}

void DrawBrickFrame(float left, float bottom, float width, float height,
    float thickness) {
    // The outer rim is a dark brick panel. Staggered seams are drawn only in
    // the rim; the inner dark inset keeps the board visually separated.
    SetColor(0.25f, 0.10f, 0.04f);
    DrawRectangle(left, bottom, width, height);
    SetColor(0.61f, 0.27f, 0.09f);
    DrawRectangle(left + 3.0f, bottom + 3.0f, width - 6.0f, height - 6.0f);
    SetColor(0.31f, 0.13f, 0.06f);
    glLineWidth(2.0f);
    glBegin(GL_LINES);
    for (float y = bottom + 18.0f; y < bottom + height; y += 18.0f) {
        glVertex2f(left, y); glVertex2f(left + width, y);
    }
    for (float y = bottom; y < bottom + height; y += 36.0f) {
        for (float x = left + 34.0f; x < left + thickness; x += 36.0f) {
            glVertex2f(x, y); glVertex2f(x, y + 18.0f);
        }
        for (float x = left + width - thickness + 10.0f; x < left + width; x += 36.0f) {
            glVertex2f(x, y); glVertex2f(x, y + 18.0f);
        }
    }
    for (float x = left + 34.0f; x < left + width; x += 36.0f) {
        glVertex2f(x, bottom); glVertex2f(x, bottom + thickness);
        glVertex2f(x, bottom + height - thickness); glVertex2f(x, bottom + height);
    }
    glEnd();
    SetColor(0.19f, 0.09f, 0.06f);
    DrawRectangle(left + thickness, bottom + thickness,
        width - thickness * 2.0f, height - thickness * 2.0f);
    glLineWidth(3.0f);
    SetColor(0.13f, 0.06f, 0.03f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(left, bottom); glVertex2f(left + width, bottom);
    glVertex2f(left + width, bottom + height); glVertex2f(left, bottom + height);
    glEnd();
}

void DrawRivet(float x, float y, float radius, bool bright) {
    SetColor(bright ? 0.42f : 0.20f, bright ? 0.19f : 0.11f, 0.06f);
    DrawEllipse(x, y, radius, radius);
    SetColor(bright ? 1.0f : 0.68f, bright ? 0.88f : 0.50f, bright ? 0.35f : 0.25f);
    DrawEllipse(x - radius * 0.22f, y + radius * 0.22f, radius * 0.22f, radius * 0.22f);
}

void DrawQuestionMark() {
    // A small line-art question mark stays crisp at every board size.
    SetColor(0.52f, 0.25f, 0.02f);
    glLineWidth(4.0f);
    glBegin(GL_LINE_STRIP);
    glVertex2f(-0.16f, 0.22f);
    glVertex2f(-0.10f, 0.32f);
    glVertex2f(0.03f, 0.34f);
    glVertex2f(0.17f, 0.27f);
    glVertex2f(0.19f, 0.16f);
    glVertex2f(0.12f, 0.07f);
    glVertex2f(0.02f, 0.00f);
    glVertex2f(0.02f, -0.13f);
    glEnd();
    DrawEllipse(0.02f, -0.25f, 0.035f, 0.035f);
}

void DrawTile(int row, int col) {
    float animation = pressAnimation[row][col];
    float size = cellSize * 0.90f;
    float centerX = boardLeft + col * cellSize + cellSize * 0.5f;
    float centerY = boardBottom + (gridSize - 1 - row) * cellSize + cellSize * 0.5f;
    // The tile compresses, rebounds slightly, then settles as the timer decays.
    float bounce = 5.0f * std::sin(animation * 3.1415926f);
    float scale = 1.0f - 0.08f * animation +
        0.04f * std::sin(animation * 3.1415926f);
    centerY += bounce;

    // Each unit block is centered at zero. These two transforms place and size
    // the block; push/pop keep that transform local to one cell.
    glPushMatrix();
    glTranslatef(centerX, centerY, 0.0f);
    glScalef(size * scale, size * scale, 1.0f);

    if (board[row][col]) {
        // Lit cells are golden question blocks with orange bevel and rivets.
        SetColor(0.43f, 0.20f, 0.02f);
        DrawRectangle(-0.5f, -0.5f, 1.0f, 1.0f);
        SetColor(0.83f, 0.43f, 0.02f);
        DrawRectangle(-0.44f, -0.44f, 0.88f, 0.88f);
        SetColor(0.98f, 0.74f, 0.02f);
        DrawRectangle(-0.39f, -0.38f, 0.78f, 0.76f);
        SetColor(1.0f, 0.88f, 0.28f);
        DrawRectangle(-0.36f, 0.30f, 0.72f, 0.035f);
        DrawQuestionMark();
        DrawRivet(-0.40f, -0.40f, 0.035f, true);
        DrawRivet(0.40f, -0.40f, 0.035f, true);
        DrawRivet(-0.40f, 0.40f, 0.035f, true);
        DrawRivet(0.40f, 0.40f, 0.035f, true);
    }
    else {
        // Unlit cells resemble used stone blocks with a raised inner face.
        SetColor(0.22f, 0.15f, 0.11f);
        DrawRectangle(-0.5f, -0.5f, 1.0f, 1.0f);
        SetColor(0.45f, 0.33f, 0.25f);
        DrawRectangle(-0.43f, -0.43f, 0.86f, 0.86f);
        SetColor(0.54f, 0.41f, 0.31f);
        DrawRectangle(-0.37f, 0.28f, 0.74f, 0.06f);
        DrawRectangle(-0.37f, -0.34f, 0.74f, 0.045f);
        DrawRivet(-0.39f, -0.39f, 0.030f, false);
        DrawRivet(0.39f, -0.39f, 0.030f, false);
        DrawRivet(-0.39f, 0.39f, 0.030f, false);
        DrawRivet(0.39f, 0.39f, 0.030f, false);
    }

    // Hint, keyboard cursor, and mouse hover get distinct Mario-style frames.
    bool isHint = (row == hintRow && col == hintCol);
    bool isCursor = (row == cursorRow && col == cursorCol && screenState == SCREEN_PLAYING);
    bool isHover = (row == hoverRow && col == hoverCol);
    if (isCursor) {
        SetColor(0.88f, 0.06f, 0.04f);
        glLineWidth(5.0f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(-0.49f, -0.49f); glVertex2f(0.49f, -0.49f);
        glVertex2f(0.49f, 0.49f); glVertex2f(-0.49f, 0.49f);
        glEnd();
        SetColor(1.0f, 1.0f, 0.91f);
        glLineWidth(2.0f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(-0.44f, -0.44f); glVertex2f(0.44f, -0.44f);
        glVertex2f(0.44f, 0.44f); glVertex2f(-0.44f, 0.44f);
        glEnd();
    }
    else if (isHover && !isHint) {
        SetColor(1.0f, 1.0f, 1.0f);
        glLineWidth(3.0f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(-0.47f, -0.47f); glVertex2f(0.47f, -0.47f);
        glVertex2f(0.47f, 0.47f); glVertex2f(-0.47f, 0.47f);
        glEnd();
    }
    if (isHint) {
        // Draw a bright pulsing cyan frame last. It stays visible over both
        // tile styles and over the red keyboard cursor.
        float pulse = 0.5f + 0.5f * std::sin(coinSpinPhase * 2.0f);
        SetColor(0.10f + 0.30f * pulse, 0.78f + 0.20f * pulse, 1.0f);
        glLineWidth(7.0f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(-0.47f, -0.47f); glVertex2f(0.47f, -0.47f);
        glVertex2f(0.47f, 0.47f); glVertex2f(-0.47f, 0.47f);
        glEnd();
        SetColor(1.0f, 1.0f, 1.0f);
        glLineWidth(2.0f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(-0.42f, -0.42f); glVertex2f(0.42f, -0.42f);
        glVertex2f(0.42f, 0.42f); glVertex2f(-0.42f, 0.42f);
        glEnd();
    }
    glPopMatrix();
}

void DrawBoard() {
    float availableWidth = static_cast<float>(windowWidth - 230);
    float availableHeight = static_cast<float>(windowHeight - 285);
    cellSize = std::min(availableWidth, availableHeight) /
        static_cast<float>(gridSize);
    cellSize = std::max(24.0f, cellSize);
    float side = cellSize * gridSize;
    boardLeft = (windowWidth - side) * 0.5f;
    boardBottom = (windowHeight - side) * 0.5f - 10.0f;

    // A brick frame surrounds the board; each tile is drawn over its dark inset.
    DrawBrickFrame(boardLeft - 18.0f, boardBottom - 18.0f,
        side + 36.0f, side + 36.0f, 18.0f);
    for (int row = 0; row < gridSize; ++row) {
        for (int col = 0; col < gridSize; ++col) {
            DrawTile(row, col);
        }
    }
}

void DrawSolidBox(float red, float green, float blue,
    float x, float y, float z, float width, float height, float depth) {
    // GLUT's cube is centered at the origin. Translate to the object's center,
    // then scale its three dimensions before drawing the six cube faces.
    SetColor(red, green, blue);
    glPushMatrix();
    glTranslatef(x, y, z);
    glScalef(width, height, depth);
    glutSolidCube(1.0f);
    glPopMatrix();
}

void Draw3DSelectionFrame(float x, float y, float z,
    float red, float green, float blue) {
    float half = THREE_D_CELL_SIZE * 0.49f;
    float thickness = 0.055f;
    float length = half * 2.0f;
    DrawSolidBox(red, green, blue, x, y, z - half, length, 0.07f, thickness);
    DrawSolidBox(red, green, blue, x, y, z + half, length, 0.07f, thickness);
    DrawSolidBox(red, green, blue, x - half, y, z, thickness, 0.07f, length);
    DrawSolidBox(red, green, blue, x + half, y, z, thickness, 0.07f, length);
}

void DrawQuestionMark3D(float centerX, float topY, float centerZ) {
    // Draw a simple question mark directly on the cube's horizontal top face.
    // Here X is left/right and Z is the upright symbol direction on the board.
    glDisable(GL_LIGHTING); // Keep the tiny symbol a crisp, flat line.
    SetColor(0.42f, 0.20f, 0.02f);
    glLineWidth(4.0f);
    glBegin(GL_LINE_STRIP);
    glVertex3f(centerX - 0.18f, topY, centerZ + 0.20f);
    glVertex3f(centerX - 0.13f, topY, centerZ + 0.31f);
    glVertex3f(centerX - 0.02f, topY, centerZ + 0.35f);
    glVertex3f(centerX + 0.13f, topY, centerZ + 0.30f);
    glVertex3f(centerX + 0.17f, topY, centerZ + 0.19f);
    glVertex3f(centerX + 0.10f, topY, centerZ + 0.09f);
    glVertex3f(centerX, topY, centerZ + 0.01f);
    glVertex3f(centerX, topY, centerZ - 0.10f);
    glEnd();
    DrawSolidBox(0.42f, 0.20f, 0.02f,
        centerX, topY + 0.008f, centerZ - 0.21f, 0.07f, 0.025f, 0.07f);
    glEnable(GL_LIGHTING);
}

void DrawTile3D(int row, int col) {
    float side = THREE_D_CELL_SIZE * gridSize;
    float centerX = -side * 0.5f + (col + 0.5f) * THREE_D_CELL_SIZE;
    float centerZ = side * 0.5f - (row + 0.5f) * THREE_D_CELL_SIZE;
    float cubeHeight = 0.42f;
    float raised = board[row][col] ? 0.16f : 0.0f;
    // The animation value moves the entire cube down and lets it rebound.
    float animation = pressAnimation[row][col];
    float pressOffset = -0.18f * animation +
        0.05f * std::sin(animation * 3.1415926f);
    float centerY = cubeHeight * 0.5f + raised + pressOffset;
    GLfloat noEmission[] = { 0.0f, 0.0f, 0.0f, 1.0f };

    if (board[row][col]) {
        GLfloat goldEmission[] = { 0.22f, 0.15f, 0.0f, 1.0f };
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, goldEmission);
        DrawSolidBox(0.42f, 0.18f, 0.025f, centerX, centerY, centerZ,
            THREE_D_CELL_SIZE * 0.91f, cubeHeight, THREE_D_CELL_SIZE * 0.91f);
        DrawSolidBox(0.98f, 0.74f, 0.02f, centerX, centerY + 0.025f, centerZ,
            THREE_D_CELL_SIZE * 0.78f, cubeHeight * 0.80f,
            THREE_D_CELL_SIZE * 0.78f);
        float topY = centerY + cubeHeight * 0.5f;
        DrawQuestionMark3D(centerX, topY + 0.02f, centerZ);
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, noEmission);
    }
    else {
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, noEmission);
        DrawSolidBox(0.24f, 0.17f, 0.12f, centerX, centerY, centerZ,
            THREE_D_CELL_SIZE * 0.91f, cubeHeight, THREE_D_CELL_SIZE * 0.91f);
        DrawSolidBox(0.45f, 0.33f, 0.25f, centerX, centerY + 0.025f, centerZ,
            THREE_D_CELL_SIZE * 0.78f, cubeHeight * 0.80f,
            THREE_D_CELL_SIZE * 0.78f);
    }

    bool isCursor = row == cursorRow && col == cursorCol &&
        screenState == SCREEN_PLAYING;
    bool isHint = row == hintRow && col == hintCol;
    bool isHover = row == hoverRow && col == hoverCol;
    // Keep selection frames just above the moving cube's top face.
    float frameY = centerY + cubeHeight * 0.5f + 0.055f;
    if (isCursor) {
        Draw3DSelectionFrame(centerX, frameY, centerZ, 0.95f, 0.08f, 0.04f);
    }
    else if (isHover) {
        Draw3DSelectionFrame(centerX, frameY, centerZ, 0.96f, 0.96f, 0.92f);
    }
    if (isHint) {
        // Hint frame is drawn last, so it remains distinct from the cursor.
        Draw3DSelectionFrame(centerX, frameY, centerZ, 0.05f, 0.95f, 1.0f);
    }
}

void DrawBoard3D() {
    float side = THREE_D_CELL_SIZE * gridSize;

    // A thick scaled cube makes the board's brown brick platform and dark rim.
    DrawSolidBox(0.30f, 0.13f, 0.055f, 0.0f, -0.30f, 0.0f,
        side + 0.78f, 0.60f, side + 0.78f);
    DrawSolidBox(0.20f, 0.08f, 0.035f, 0.0f, -0.005f, 0.0f,
        side + 0.32f, 0.05f, side + 0.32f);

    // Four raised rim blocks frame the cells without covering their surfaces.
    float rimY = 0.12f;
    float rimHeight = 0.24f;
    float rimOffset = side * 0.5f + 0.25f;
    DrawSolidBox(0.48f, 0.22f, 0.08f, -rimOffset, rimY, 0.0f,
        0.30f, rimHeight, side + 0.78f);
    DrawSolidBox(0.48f, 0.22f, 0.08f, rimOffset, rimY, 0.0f,
        0.30f, rimHeight, side + 0.78f);
    DrawSolidBox(0.55f, 0.27f, 0.09f, 0.0f, rimY, -rimOffset,
        side + 0.78f, rimHeight, 0.30f);
    DrawSolidBox(0.55f, 0.27f, 0.09f, 0.0f, rimY, rimOffset,
        side + 0.78f, rimHeight, 0.30f);

    for (int row = 0; row < gridSize; ++row) {
        for (int col = 0; col < gridSize; ++col) {
            DrawTile3D(row, col);
        }
    }
}

void Draw3DPipe(float x, float height) {
    float groundY = -0.68f;
    const float shaftRadius = 0.48f;
    const float rimRadius = 0.68f;
    const float rimHeight = 0.34f;
    GLUquadric* pipe = gluNewQuadric();
    if (pipe == NULL) {
        return;
    }
    gluQuadricNormals(pipe, GLU_SMOOTH);

    glPushMatrix();
    glTranslatef(x, groundY, 0.0f);
    // GLU cylinders point along local +Z. Rotating -90 degrees around X
    // points their length upward along world +Y.
    glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);

    SetColor(0.03f, 0.55f, 0.07f);
    gluDisk(pipe, 0.0, shaftRadius, 32, 1); // Flat foot at the brick ground.
    gluCylinder(pipe, shaftRadius, shaftRadius,
        height - rimHeight, 32, 4);

    // A second, wider cylinder forms the recognizable pipe collar.
    glTranslatef(0.0f, 0.0f, height - rimHeight);
    SetColor(0.02f, 0.70f, 0.08f);
    gluCylinder(pipe, rimRadius, rimRadius, rimHeight, 32, 2);
    glTranslatef(0.0f, 0.0f, rimHeight);
    SetColor(0.08f, 0.82f, 0.12f);
    gluDisk(pipe, shaftRadius, rimRadius, 32, 1); // Bright top rim ring.
    SetColor(0.015f, 0.25f, 0.035f);
    gluDisk(pipe, 0.0, shaftRadius, 32, 1); // Dark inside of the pipe opening.

    glPopMatrix();
    gluDeleteQuadric(pipe);
}

void Draw3DScene() {
    float side = THREE_D_CELL_SIZE * gridSize;
    // Mario scenery is drawn as a screen-space backdrop before this 3D pass,
    // so the objects need no giant ground plane.
    Draw3DPipe(-side * 0.5f - 1.75f, 2.35f);
    Draw3DPipe(side * 0.5f + 1.75f, 2.75f);

    if (screenState != SCREEN_MENU) {
        DrawBoard3D();
    }
}

void Setup3DView() {
    float aspect = static_cast<float>(std::max(1, windowWidth)) /
        static_cast<float>(std::max(1, windowHeight));
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(50.0, static_cast<double>(aspect), 0.1, 100.0);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    float orbitRadians = cameraOrbitDegrees * 3.1415926f / 180.0f;
    float eyeX = THREE_D_CAMERA_DISTANCE * std::sin(orbitRadians);
    float eyeZ = THREE_D_CAMERA_DISTANCE * std::cos(orbitRadians);
    gluLookAt(eyeX, cameraTiltHeight, eyeZ,
        0.0, 0.0, 0.0, 0.0, 1.0, 0.0);

    // Set lighting after the camera transform so the light is placed in the
    // same world coordinates as the board.
    GLfloat ambient[] = { 0.55f, 0.55f, 0.55f, 1.0f };
    GLfloat diffuse[] = { 0.95f, 0.95f, 0.95f, 1.0f };
    GLfloat lightPosition[] = { 0.0f, 12.0f, 8.0f, 1.0f };
    glLightfv(GL_LIGHT0, GL_AMBIENT, ambient);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
    glLightfv(GL_LIGHT0, GL_POSITION, lightPosition);
}

void DrawShadowText(float x, float y, const std::string& text,
    float red, float green, float blue,
    void* font = GLUT_BITMAP_HELVETICA_18) {
    SetColor(0.18f, 0.08f, 0.04f);
    DrawText(x + 2.0f, y - 2.0f, text, font);
    SetColor(red, green, blue);
    DrawText(x, y, text, font);
}

void DrawCenteredShadowText(float centerX, float y, const std::string& text,
    float red, float green, float blue,
    void* font = GLUT_BITMAP_HELVETICA_18) {
    int pixelWidth = 0;
    for (std::string::const_iterator it = text.begin(); it != text.end(); ++it) {
        pixelWidth += glutBitmapWidth(font, static_cast<unsigned char>(*it));
    }
    DrawShadowText(centerX - pixelWidth * 0.5f, y, text, red, green, blue, font);
}

void DrawCoin(float centerX, float centerY, float radius) {
    // Width changes with the cosine phase to fake a spinning coin in 2D.
    float widthScale = 0.30f + 0.70f * std::fabs(std::cos(coinSpinPhase));
    SetColor(0.55f, 0.29f, 0.02f);
    DrawEllipse(centerX, centerY, radius * widthScale + 2.0f, radius + 2.0f);
    SetColor(1.0f, 0.68f, 0.02f);
    DrawEllipse(centerX, centerY, radius * widthScale, radius);
    SetColor(1.0f, 0.88f, 0.25f);
    DrawEllipse(centerX - radius * 0.15f, centerY + radius * 0.15f,
        radius * widthScale * 0.40f, radius * 0.72f);
}

void DrawStar(float centerX, float centerY, float radius) {
    // Ten alternating outer/inner points are filled as a fan of triangles.
    float x[10];
    float y[10];
    for (int i = 0; i < 10; ++i) {
        float angle = 1.5707963f + i * 0.6283185f;
        float pointRadius = (i % 2 == 0) ? radius : radius * 0.45f;
        x[i] = centerX + std::cos(angle) * pointRadius;
        y[i] = centerY + std::sin(angle) * pointRadius;
    }
    SetColor(1.0f, 0.78f, 0.05f);
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < 10; ++i) {
        int next = (i + 1) % 10;
        glVertex2f(centerX, centerY);
        glVertex2f(x[i], y[i]);
        glVertex2f(x[next], y[next]);
    }
    glEnd();
    SetColor(0.52f, 0.25f, 0.02f);
    glLineWidth(2.0f);
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < 10; ++i) glVertex2f(x[i], y[i]);
    glEnd();
}

void DrawTitleBanner(float centerX, float bottom, float width, float height) {
    DrawBrickFrame(centerX - width * 0.5f, bottom, width, height, 26.0f);
    DrawCenteredShadowText(centerX, bottom + height - 67.0f, "LIGHTS OUT",
        1.0f, 0.88f, 0.28f, GLUT_BITMAP_TIMES_ROMAN_24);
    DrawCenteredShadowText(centerX, bottom + height - 99.0f, "MARIO EDITION",
        1.0f, 1.0f, 1.0f, GLUT_BITMAP_HELVETICA_18);

    float buttonWidth = std::min(width - 140.0f, 240.0f);
    float buttonLeft = centerX - buttonWidth * 0.5f;
    float buttonBottom = bottom + 47.0f;
    SetColor(0.38f, 0.07f, 0.04f);
    DrawRectangle(buttonLeft, buttonBottom, buttonWidth, 42.0f);
    SetColor(0.88f, 0.16f, 0.06f);
    DrawRectangle(buttonLeft + 4.0f, buttonBottom + 4.0f,
        buttonWidth - 8.0f, 34.0f);
    if (promptBlink) {
        DrawCenteredShadowText(centerX, buttonBottom + 13.0f,
            "START",
            1.0f, 0.96f, 0.78f);
    }
    else {
        DrawCenteredShadowText(centerX, buttonBottom + 13.0f,
            "START",
            1.0f, 0.80f, 0.24f);
    }
}

void DrawScreenOverlay(float red, float green, float blue, float alpha) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(red, green, blue, alpha);
    DrawRectangle(0.0f, 0.0f, static_cast<float>(windowWidth),
        static_cast<float>(windowHeight));
    glDisable(GL_BLEND);
}

std::string PadNumber(int value, int digits) {
    std::string text = std::to_string(value);
    while (static_cast<int>(text.length()) < digits) {
        text = "0" + text;
    }
    return text;
}

void DrawHUD() {
    float centerX = windowWidth * 0.5f;
    if (screenState == SCREEN_MENU) {
        float bannerWidth = std::min(600.0f, static_cast<float>(windowWidth - 50));
        float bannerHeight = 220.0f;
        float bannerBottom = windowHeight * 0.49f;
        DrawTitleBanner(centerX, bannerBottom, bannerWidth, bannerHeight);
        DrawCenteredShadowText(centerX, bannerBottom - 36.0f,
            std::string("CURRENT MODE: ") +
            (diagonalMode ? "DIAGONAL" : "NORMAL"),
            1.0f, 0.87f, 0.24f);
        DrawCenteredShadowText(centerX, 70.0f,
            "BEST SCORE " + std::to_string(bestScore),
            1.0f, 0.88f, 0.28f);
        return;
    }

    // Five evenly spaced arcade readouts keep the status row centered at any width.
    const std::string labels[5] = {
        "MARIO LIGHTS",
        "WORLD 1-" + std::to_string(levelNumber),
        "MOVES x" + PadNumber(moveCount, 2),
        "TIME " + PadNumber(std::min(elapsedSeconds, 999), 3),
        "HINTS x" + std::to_string(hintsRemaining)
    };
    for (int i = 0; i < 5; ++i) {
        float x = 24.0f + i * (windowWidth - 48.0f) / 5.0f;
        DrawShadowText(x, windowHeight - 37.0f, labels[i],
            (i == 0 || i == 1) ? 1.0f : 1.0f,
            (i == 0 || i == 1) ? 0.86f : 1.0f,
            (i == 0 || i == 1) ? 0.24f : 1.0f);
    }
    DrawCoin(static_cast<float>(windowWidth) - 24.0f, windowHeight - 29.0f, 12.0f);

    if (!is3DMode) {
        DrawBoard(); // The 3D board was already drawn with the perspective camera.
    }
    if (screenState == SCREEN_PAUSED) {
        DrawScreenOverlay(0.08f, 0.07f, 0.12f, 0.72f);
        DrawBrickFrame(centerX - 210.0f, windowHeight * 0.43f,
            420.0f, 120.0f, 20.0f);
        DrawCenteredShadowText(centerX, windowHeight * 0.48f, "PAUSED",
            1.0f, 0.88f, 0.25f, GLUT_BITMAP_TIMES_ROMAN_24);
    }
    else if (screenState == SCREEN_WON) {
        DrawScreenOverlay(0.04f, 0.08f, 0.12f, 0.68f);
        DrawBrickFrame(centerX - 250.0f, windowHeight * 0.36f,
            500.0f, 250.0f, 24.0f);
        DrawCenteredShadowText(centerX, windowHeight * 0.61f, "COURSE CLEAR!",
            1.0f, 0.91f, 0.25f, GLUT_BITMAP_TIMES_ROMAN_24);
        for (int i = 0; i < currentStars; ++i) {
            DrawStar(centerX + (i - 1) * 58.0f, windowHeight * 0.55f, 22.0f);
        }
        DrawCenteredShadowText(centerX, windowHeight * 0.47f,
            "MOVES " + PadNumber(moveCount, 2) +
            "    TIME " + PadNumber(elapsedSeconds, 3),
            1.0f, 1.0f, 1.0f);
        DrawCenteredShadowText(centerX, windowHeight * 0.42f,
            "SCORE " + std::to_string(currentScore) +
            "    BEST " + std::to_string(bestScore),
            1.0f, 0.88f, 0.28f);
    }
}

void OnDisplay() {
    // Color and depth are both cleared so nearer cubes cover farther objects.
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    if (is3DMode) {
        // Draw the same orthographic Mario sky, clouds, hills, pipes, and
        // brick ground used in 2D before placing any perspective objects.
        // The background must not write depth, so the following depth clear
        // leaves a clean buffer for the board and 3D pipes.
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glDisable(GL_LIGHT0);
        glDepthMask(GL_FALSE);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        gluOrtho2D(0.0, static_cast<double>(windowWidth),
            0.0, static_cast<double>(windowHeight));
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        SetColor(0.36f, 0.58f, 0.99f);
        DrawRectangle(0.0f, 0.0f, static_cast<float>(windowWidth),
            static_cast<float>(windowHeight));
        DrawScenery();
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);

        glEnable(GL_DEPTH_TEST);
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        glEnable(GL_COLOR_MATERIAL);
        glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
        glEnable(GL_NORMALIZE);
        Setup3DView();
        Draw3DScene();

        // Save the 3D camera matrices now; the HUD below replaces them with
        // orthographic matrices, while mouse picking still needs these ones.
        glGetDoublev(GL_MODELVIEW_MATRIX, pickModelView);
        glGetDoublev(GL_PROJECTION_MATRIX, pickProjection);
        glGetIntegerv(GL_VIEWPORT, pickViewport);
        pickMatricesReady = true;

        // The HUD is drawn in screen pixels, so turn off 3D lighting/depth and
        // switch to the same orthographic coordinates used by the 2D version.
        glDisable(GL_LIGHTING);
        glDisable(GL_LIGHT0);
        glDisable(GL_COLOR_MATERIAL);
        glDisable(GL_NORMALIZE);
        glDisable(GL_DEPTH_TEST);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        gluOrtho2D(0.0, static_cast<double>(windowWidth),
            0.0, static_cast<double>(windowHeight));
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        DrawHUD();
    }
    else {
        pickMatricesReady = false;
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glDisable(GL_LIGHT0);
        glDisable(GL_COLOR_MATERIAL);
        glDisable(GL_NORMALIZE);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        gluOrtho2D(0.0, static_cast<double>(windowWidth),
            0.0, static_cast<double>(windowHeight));
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();

        // The original sky, clouds, hills, pipes, and 2D board remain intact.
        SetColor(0.36f, 0.58f, 0.99f);
        DrawRectangle(0.0f, 0.0f, static_cast<float>(windowWidth),
            static_cast<float>(windowHeight));
        DrawScenery();
        DrawHUD();
    }
    glutSwapBuffers();
}

void OnReshape(int width, int height) {
    windowWidth = std::max(1, width);
    windowHeight = std::max(1, height);
    glViewport(0, 0, windowWidth, windowHeight);

    // Keep a matching projection after resize. OnDisplay rebuilds it too,
    // but this makes the active matrix state explicit between frames.
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    if (is3DMode) {
        double aspect = static_cast<double>(windowWidth) / windowHeight;
        gluPerspective(50.0, aspect, 0.1, 100.0);
    }
    else {
        gluOrtho2D(0.0, static_cast<double>(windowWidth),
            0.0, static_cast<double>(windowHeight));
    }
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    pickMatricesReady = false;
    glutPostRedisplay();
}

void OnTimer(int) {
#ifdef _WIN32
    // GLUT character input depends on the active keyboard layout. Poll the
    // Windows virtual keys here and dispatch only each press's down edge.
    PollKeyboardShortcuts();
#endif

    // One elapsed-tick update sends any needed MIDI note changes without
    // waiting or creating another thread.
    UpdateBackgroundMusic(16);

    coinSpinPhase += 0.12f;
    if (coinSpinPhase > 6.2831853f) {
        coinSpinPhase -= 6.2831853f;
    }
    uiBlinkMs += 16;
    if (uiBlinkMs >= 480) {
        uiBlinkMs = 0;
        promptBlink = !promptBlink;
    }

    // The timer runs every 16 ms. Accumulating that interval gives a simple
    // one-second game clock while also advancing the short press animations.
    if (screenState == SCREEN_PLAYING) {
        timerRemainderMs += 16;
        if (timerRemainderMs >= 1000) {
            ++elapsedSeconds;
            timerRemainderMs -= 1000;
        }
    }

    for (int row = 0; row < gridSize; ++row) {
        for (int col = 0; col < gridSize; ++col) {
            pressAnimation[row][col] = std::max(0.0f, pressAnimation[row][col] - 0.08f);
        }
    }
    glutPostRedisplay();
    glutTimerFunc(16, OnTimer, 0);
}

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH);
    glutInitWindowSize(WINDOW_START_WIDTH, WINDOW_START_HEIGHT);
    glutCreateWindow("Lights Out - OpenGL / GLUT");

    glClearColor(0.36f, 0.58f, 0.99f, 1.0f);
    glClearDepth(1.0);
    glDisable(GL_DEPTH_TEST); // The first version is intentionally 2D.

    InitializeSoundBuffers();
    InitializeBackgroundMusic();
    std::atexit(ShutdownAudio);
    InitializeGame();
    glutDisplayFunc(OnDisplay);
    glutReshapeFunc(OnReshape);
    glutMouseFunc(OnMouseClick);
    glutPassiveMotionFunc(OnPassiveMouseMove);
    glutKeyboardFunc(OnKeyboard);
    glutSpecialFunc(OnSpecialKey);
    glutTimerFunc(16, OnTimer, 0);
    glutMainLoop();
    return 0;
}

