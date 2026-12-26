@linux @isolated
Feature: A card changed by another app while it is open
  As a Holder user
  I want changes made elsewhere to be kept when I go on typing
  So that no version of my card is lost

  Scenario: Merge what can be merged, and otherwise keep both versions
    Given the Holder frontend is running
    When I create project "Shared Editing Project"
    And I create a new card
    And I replace the editor text with
      """
      # Shared Card

      First words

      Middle words

      Last words
      """
    Then I should see a card titled "Shared Card"
    When another app changes "First words" to "First words from elsewhere" in card "Shared Card"
    And I replace all "Last words" with "Last words from here"
    Then the editor should contain "First words from elsewhere"
    And the editor should contain "Last words from here"
    And card "Shared Card" should be saved with "First words from elsewhere"
    And card "Shared Card" should be saved with "Last words from here"
    When another app changes "Middle words" to "Their words" in card "Shared Card"
    And I replace all "Middle words" with "My words"
    Then card "Shared Card" should be saved with "My words"
    And the editor should contain "My words"
    And card "Shared Card (conflicted copy)" should be saved with "Their words"
    And I should see a card titled "Shared Card (conflicted copy)"

  Scenario: Leave a title another app changed alone
    Given the Holder frontend is running
    When I create project "Renaming Project"
    And I create a new card
    And I replace the editor text with
      """
      # Old Title

      My words
      """
    Then I should see a card titled "Old Title"
    When another app renames card "Old Title" to "New Title"
    And I replace all "My words" with "My second words"
    Then card "New Title" should be saved with "My second words"
    When I replace all "My second words" with "My third words"
    Then card "New Title" should be saved with "My third words"
