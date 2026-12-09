#include <Mahjong/MahjongGame.h>
#include <random>

// The members of `MahjongGame` for the practice mode (`PracticeTable.h`)
namespace BECore::Mahjong {

    bool MahjongGame::CanPractice() const {
        return !_onlineTable && !(_setupOpen && !_homeOpen) && !_statsOpen && !_onlineOpen && !_tutorial.IsOpen();
    }

    bool MahjongGame::OpenPractice() {
        std::random_device device;
        return OpenPractice(device());
    }

    bool MahjongGame::OpenPractice(uint32_t seed) {
        if (!CanPractice() || _practice.IsOpen() || !_practice.Open(seed)) {
            return false;
        }
        _practiceFromHome = _homeOpen;
        _setupOpen = false;
        _homeOpen = false;
        CloseOptions();
        CloseRules();
        CloseReview();
        return true;
    }

    void MahjongGame::ClosePractice() {
        const bool toHome = _practice.IsOpen() && _practiceFromHome;
        _practice.Close();
        if (toHome) {
            OpenHome();
        }
    }

    bool MahjongGame::IsPracticeOpen() const {
        return _practice.IsOpen();
    }

    const PracticeSession& MahjongGame::GetPractice() const {
        return _practice.GetPractice();
    }

    bool MahjongGame::AnswerPractice(Tile tile) {
        return _practice.Answer(tile);
    }

    bool MahjongGame::NextPractice() {
        return _practice.Next();
    }

    bool MahjongGame::PracticeHasLogs() const {
        return _practice.HasLogs();
    }

    bool MahjongGame::SetPracticeFromLogs(bool fromLogs) {
        return _practice.SetFromLogs(fromLogs);
    }

    bool MahjongGame::PracticeFromLogs() const {
        return _practice.FromLogs();
    }

}  // namespace BECore::Mahjong
