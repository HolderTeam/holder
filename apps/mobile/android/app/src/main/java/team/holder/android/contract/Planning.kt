// Generated from contract/interface by compiler. Do not edit; run make -C contract update.
package team.holder.android.contract

/** Outcome of the bounded search. */
enum class PlanStatus(val value: String) {
    FOUND("found"),
    UNREACHABLE("unreachable"),
    BUDGET_EXHAUSTED("budget_exhausted"),
}

/** The fact that must have a value. */
enum class KnownFactKind(val value: String) {
    DOCUMENT_LANGUAGE_SAMPLE("document.language_sample"),
    DOCUMENT_SOURCE_LANGUAGE("document.source_language"),
    OCR_CONFIGURATION("ocr.configuration"),
    TITLE_USABLE("title.usable"),
    TITLE_SOURCE_TEXT_AVAILABLE("title.source_text_available"),
    TITLE_MODEL_READY("title.model_ready"),
}

/** The fact that successful execution may establish. */
enum class ObserveFactKind(val value: String) {
    DOCUMENT_LANGUAGE_SAMPLE("document.language_sample"),
    DOCUMENT_SOURCE_LANGUAGE("document.source_language"),
    OCR_CONFIGURATION("ocr.configuration"),
    TITLE_USABLE("title.usable"),
    TITLE_SOURCE_TEXT_AVAILABLE("title.source_text_available"),
    TITLE_MODEL_READY("title.model_ready"),
}

sealed interface Fact

/** The result of searching from the supplied State. */
data class Plan(
    /** Outcome of the bounded search. */
    val status: PlanStatus,
    /** Ordered steps. Empty when the Goal already holds or no plan was found. */
    val actionIds: List<String>,
)

/** Observed facts for one input and run. */
data class State(
    /** At most one observed value per fact kind. Absence means unknown. */
    val facts: List<Fact>,
)

/** A condition requiring a value of the specified fact kind. */
data class Known(
    /** The fact that must have a value. */
    val factKind: KnownFactKind,
)

/** Require an exact fact or any value of a fact kind. */
data class Condition(
    /** The required value, when matching by equality. */
    val exact: Fact? = null,
    /** The required fact kind, when matching by presence. */
    val known: Known? = null,
)

/** Conditions to satisfy together. */
data class Goal(
    /** Every condition must hold. */
    val conditions: List<Condition>,
)

/** An effect whose value can only be supplied by execution. */
data class Observe(
    /** The fact that successful execution may establish. */
    val factKind: ObserveFactKind,
)

/** Project one assignment or one observation. */
data class Effect(
    /** The exact value projected by this Action. */
    val assign: Fact? = null,
    /** The fact whose value this Action may learn. */
    val observe: Observe? = null,
)

/** An available step offered by the host. */
data class Action(
    /** Identifies the Action with its inputs bound for this request. */
    val actionId: String,
    /** Conditions that must hold before the step. */
    val preconditions: List<Condition>,
    /** Projected assignments and observations if the step succeeds. */
    val effects: List<Effect>,
    /** Relative cost of the step. */
    val cost: Int,
)

/** Inputs to a bounded, context-free planning call. */
data class PlanningRequest(
    /** The observed State. */
    val state: State,
    /** The Goal to satisfy. */
    val goal: Goal,
    /** Available Actions in stable order, with unique IDs. */
    val actions: List<Action>,
    /** Maximum number of projected States expanded. */
    val maxExpansions: Int,
)

/** The planning operations of core's C API. Each fails with a [ContractException]. */
object Planning {
    init {
        System.loadLibrary("holder_jni")
    }

    /**
     * Find a lowest-cost sequence of Actions that projects the Goal.
     * Equal-cost choices follow discovery order using the supplied Action order.
     * Exactly one form is required per condition and effect. An observation
     * can support a presence condition during search, but cannot establish
     * equality to a concrete value. Projected facts are never observations.
     * The operation does not execute Actions or mutate the input State.
     */
    external fun planActions(
        request: PlanningRequest,
    ): Plan
}
