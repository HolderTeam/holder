package team.holder.android

import team.holder.android.editor.CardText
import team.holder.android.editor.StoredCard

/** Changes a card's text from whatever it is now. */
internal fun updateCardText(projectId: String, cardId: String, title: String, content: String): StoredCard =
    HolderNative.updateCard(
        projectId, cardId, CardText(title, content), HolderNative.getStoredCard(projectId, cardId).revision,
    )
