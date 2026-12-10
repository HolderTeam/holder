@linux
Feature: Search and translate a scanned PDF with the installed daemon

  @isolated @packaged_pdf
  Scenario: Reopen a translated French scan after rebuilding the project
    Given two projects contain the same French scan
    And the Holder frontend is running
    When I open the scanned page from project search
    Then the PDF preview should show "Page 2 of 2"
    When I click the PDF control "Text"
    Then the PDF text should contain "UNE FICHE PAR IDÉE"
    When I preview an English translation of the PDF
    Then the PDF preview should show "Unsaved English translation"
    And the PDF text should contain "idea"
    When I click the PDF control "Save Translation"
    Then the PDF preview should show "Saved English translation"
    When I reopen Holder after rebuilding the PDF project
    And I open the scanned page from project search
    And I click the PDF control "Text"
    And I click the PDF control "Open Saved Translation"
    Then the PDF preview should show "Saved English translation"
    And the PDF preview should show "Page 2 of 2"
    And the PDF text should contain "idea"
