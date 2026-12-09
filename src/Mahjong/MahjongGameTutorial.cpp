#include <Mahjong/MahjongGame.h>
#include <Mahjong/Table/TutorialFacts.h>

// The members of `MahjongGame` for the tutorial (`TutorialTable.h`) and its progress
namespace BECore::Mahjong {

    namespace {

        /// Neither answered nor passed by: the offer is not finished and the guided hand was never begun.
        bool OfferUnanswered(const TutorialProgress& progress) {
            const TutorialRecord* offer = progress.Find(TutorialStepNames::offer);
            return (offer == nullptr || offer->state == TutorialRecordState::InProgress) && progress.Find(TutorialStepNames::firstHand) == nullptr;
        }

    }  // namespace

    bool MahjongGame::OpenTutorial(const TutorialScript& script) {
        if (_onlineTable || !_tutorial.Open(script)) {
            return false;
        }
        // Not through `CloseSetup()`: what is known of the `Setup` under the table stays for when the tutorial ends
        _setupOpen = false;
        _homeOpen = false;
        _tutorialOfferDue = false;
        _practice.Close();
        CloseOptions();
        CloseStats();
        CloseRules();
        CloseReview();
        CloseOnline();
        return true;
    }

    void MahjongGame::EndTutorial() {
        if (_tutorial.IsOpen()) {
            OpenSetup();  // which closes the table
        }
    }

    bool MahjongGame::IsTutorialOfferDue() const {
        return _tutorialOfferDue && OfferUnanswered(_tutorialProgress);
    }

    void MahjongGame::ApplySavedTutorial() {
        std::expected<MahjongTutorialSave, SaveProblem> loaded = _store.LoadTutorial();
        if (!loaded && loaded.error().kind == SaveProblemKind::Broken) {
            LOG_WARNING("MahjongGame: the saved progress of the tutorial is not used: {}", loaded.error().detail);
        }
        _tutorialProgress = loaded ? std::move(loaded->progress) : TutorialProgress{};
        _savedTutorialVersion = _tutorialProgress.GetVersion();
    }

    void MahjongGame::WriteTutorialSave() {
        if (_tutorialProgress.GetVersion() == _savedTutorialVersion) {
            return;
        }
        _savedTutorialVersion = _tutorialProgress.GetVersion();  // a failed write is one warning and is not retried until something changes
        MahjongTutorialSave save;
        save.progress = _tutorialProgress;
        _store.SaveTutorial(save);
    }

}  // namespace BECore::Mahjong
