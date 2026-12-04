#pragma once

#include <QVector>
#include "models/TrainingModels.hpp"

namespace devdialogue::services::training_bank {

const QVector<models::FlashcardItem>& allFlashcards();

} // namespace devdialogue::services::training_bank
