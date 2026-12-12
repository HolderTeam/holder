@linux
Feature: Search and translate a scanned PDF with the installed daemon

  @isolated @packaged_pdf
  Scenario: Reopen a translated French scan after rebuilding the project
    Given a PDF source card and a separate project with a French scan
    And the Holder frontend is running
    When I open the PDF source card
    And I attach the PDF fixture "Locke"
    Then the PDF preview should show "Page 1 of 12"
    When I click the PDF control "Text"
    Then the PDF text should contain "NEW METHOD"
    When I attach the PDF fixture "French scan"
    Then the PDF preview should show "Page 1 of 2"
    When I load a project revision with both PDFs in one Resource
    And I open the scanned page from project search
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
    When I open the translated page from project search
    Then the PDF preview should show "Saved English translation"
    And the PDF preview should show "Page 2 of 2"
    And the PDF text should contain "idea"
    When I click the PDF control "Text"
    Then the PDF preview should show "Page 2 of 2"
