@linux
Feature: Core app run book
  As a Holder user
  I want the app to start and support the main card workflows
  So that I can create, organise, find, connect, and recover my cards

  Scenario: Arrive in the app shell
    Given the Holder frontend is running
    Then I should see the app shell

  Scenario: Create a project
    Given the Holder frontend is running
    When I create project "Runbook Project"
    Then I should see project "Runbook Project"

  Scenario: Create a card from the toolbar
    Given the Holder frontend is running
    When I create a new card
    Then I should see a card titled "Untitled"

  Scenario: Edit a card and find it from search
    Given the Holder frontend is running
    When I replace the editor text with
      """
      # Runbook Search Card

      This card includes runbook-search-token.
      """
    Then I should see save state "Autosaved"
    And I should see a card titled "Runbook Search Card"
    When I search cards for "includes"
    Then I should see search result "Runbook Search Card"
    When I open sidebar card "Runbook Search Card"
    Then the editor should contain "runbook-search-token"

  Scenario: Use find and replace in the editor
    Given the Holder frontend is running
    When I replace all "runbook-search-token" with "runbook-replaced-token"
    Then the editor should contain "runbook-replaced-token"
    And the editor should not contain "runbook-search-token"
    Then I should see save state "Autosaved"
    When I search cards for "replaced"
    Then I should see search result "Runbook Search Card"

  Scenario: Open History for a saved card
    Given the Holder frontend is running
    When I open Card Details on "History"
    And I pick saved version 1
    Then I should see Card Details content "Since this version"
    And I should see Card Details content "This change"
    When I go back to the card

  @isolated @history_fixture
  Scenario: Show a fixture-backed History comparison
    Given the Holder frontend is running
    When I select project "History Fixture Project"
    And I search cards for "History Fixture Card"
    And I open sidebar card "History Fixture Card"
    And I open Card Details on "History"
    And I pick saved version 1
    Then I should see Card Details content "This change"
    And I should see History diff "Fixture revised history body"
    When I go back to the card
    And I replace the editor text with
      """
      # History Fixture Card

      Fixture saved while History is open.
      """
    Then I should see save state "Autosaved"
    When I pick saved version 1
    Then I should see History diff "Fixture revised history body"

  Scenario: Toggle find and replace panel visibility
    Given the Holder frontend is running
    When I open find and replace
    Then I should see the find and replace panel
    When I toggle find and replace
    Then I should not see the find and replace panel
    When I toggle find and replace
    Then I should see the find and replace panel

  Scenario: Open preferences
    Given the Holder frontend is running
    When I open preferences
    Then I should see preferences options
    When I close preferences
    Then I should not see preferences

  Scenario: Open Troubleshooting
    Given the Holder frontend is running
    When I open Troubleshooting
    Then Troubleshooting should show "Its service is running."
    And Troubleshooting should show "What Holder has been doing"
    When I close About Holder

  Scenario: Use search and AI side panels
    Given the Holder frontend is running
    Then I should see the search panel
    When I toggle the AI panel
    Then I should see the AI panel
    And I toggle the AI panel

  Scenario: Use the terminal
    Given the Holder frontend is running
    When I show the terminal
    Then I should see the terminal
    When I hide the terminal
    Then I should not see the terminal

  Scenario: Use Flowboard
    Given the Holder frontend is running
    When I select project "Runbook Project"
    And I open sidebar card "Runbook Search Card"
    And I open the project place "Flowboard"
    Then I should see flowboard card "Runbook Search Card"
    When I create a child card from flowboard card "Runbook Search Card"
    And I replace the editor text with
      """
      # Flowboard Child Card

      This child was created from the Flowboard shortcut.
      """
    Then I should see save state "Autosaved"
    And I should see a card titled "Flowboard Child Card"
    And I should see flowboard card "Runbook Search Card"

  Scenario: Use Connections
    Given the Holder frontend is running
    When I select project "Runbook Project"
    And I search cards for "Flowboard Child Card"
    And I open sidebar card "Flowboard Child Card"
    And I open Card Details on "Links"
    Then I should see Connections parent "Runbook Search Card"
    When I add a graph link from the selected card to "Runbook Search Card"
    Then I should see a Connections graph link to "Runbook Search Card"

  Scenario: Make a script
    Given the Holder frontend is running
    When I select project "Runbook Project"
    And I open the project place "Scripts"
    And I press "New Script" in the project's place
    Then I should see place content "Saved as you type."
    And project "Runbook Project" should have the script "New Script"
    When I press "Back" in the project's place
    Then I should see place content "Holder asks before it runs for the first time."
    When I press "Run" in the project's place
    Then I should see place content "Scripts Need Python"
    When I press "Not Now" in the project's place
    And I open the project place "Flowboard"
    And I search cards for "what the script does"
    Then I should see search result "New Script"
    When I open search result "New Script"
    Then I should see place content "Holder asks before it runs for the first time."

  Scenario: Walk the project's places
    Given the Holder frontend is running
    When I open the project place "Connections"
    Then I should see place content "Runbook Search Card"
    When I open the project place "Milestones"
    Then I should see place content "Milestones"
    When I open the project place "Resources"
    Then I should see place content "No resources in this project."
    When I open the project place "Trash"
    Then I should see place content "No deleted items in this project."
    When I open sidebar card "Runbook Search Card"
    Then the editor should contain "runbook-replaced-token"

  Scenario: Add, filter, and delete a project resource
    Given the Holder frontend is running
    When I open the project place "Resources"
    And I add URL resource "Runbook Resource" with URI "https://holder.team/runbook"
    Then I should see place content "Runbook Resource"
    When I filter resources for "Runbook"
    Then I should see place content "Runbook Resource"
    When I delete resource "Runbook Resource"
    Then I should see place content "No resources in this project."

  Scenario: Move a card to Trash and restore it
    Given the Holder frontend is running
    When I select project "Runbook Project"
    And I search cards for "Flowboard Child Card"
    And I open sidebar card "Flowboard Child Card"
    And I move card "Flowboard Child Card" to Trash
    And I open the project place "Trash"
    Then I should see trashed card "Flowboard Child Card"
    When I restore card "Flowboard Child Card" from Trash
    Then I should see place content "No deleted items in this project."
    And I should see flowboard card "Flowboard Child Card"
