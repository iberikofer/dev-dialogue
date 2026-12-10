#pragma once

#include <QVariantMap>

namespace devdialogue::viewmodels {

// The advice of a report, the same on the report screen and in the PDF:
// {
//   titles:      { study, answer, behaviour, preparation },
//   criteria:    { accuracy: { name, tip }, completeness: …, terminology: …, clarity: … },
//   behaviour:   [text], preparation: [text]
// }
QVariantMap reportTips(bool uk);

} // namespace devdialogue::viewmodels
