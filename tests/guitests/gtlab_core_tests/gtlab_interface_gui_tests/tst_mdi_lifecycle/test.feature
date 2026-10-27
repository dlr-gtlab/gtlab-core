
Feature: Test the lifecycle of viewers opened by the GUI launcher

    Scenario: Setup

        Given GTlab is running
          And only the modules 'Test Datamodel Interface, Test Mdi Interface, Test Mdi Interface Ext' are included at startup


    Scenario: A viewer bound to a data object is closed once the object is deleted

        Given GTlab is running
         When the dock widget 'GUI Item Flags' is opened
           And the 'closeAllItems' button in the dock widget 'GUI Item Flags' is pressed
        Then no mdi tab is open
          # a viewer bound to an object is refused if no object is given
         When the 'openBoundWithoutData' button in the dock widget 'GUI Item Flags' is pressed
        Then no mdi tab is open
          # open the viewer for object A
         When the 'openBoundA' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Bound Viewer (Object A)' exists
          And the mdi tab 'Bound Viewer (Object A)' is focused
          And the widget of type 'QLabel' with the inscription 'data: Object A' exists
          # opening the viewer for the same object again does not open a second tab
         When the 'openBoundA' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Bound Viewer (Object A)' exists once
          And the mdi tab 'Bound Viewer (Object A)' is focused
          # deleting the data object closes the bound viewer
         When the 'deleteObjectA' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Bound Viewer (Object A)' is closed
          And no mdi tab is open
          # the recreated object can be displayed in a new viewer
         When the 'openBoundA' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Bound Viewer (Object A)' exists
          And the mdi tab 'Bound Viewer (Object A)' is focused
          And the widget of type 'QLabel' with the inscription 'data: Object A' exists


    Scenario: Reopening a viewer reuses the tab and shows the new object

        Given GTlab is running
         When the dock widget 'GUI Item Flags' is opened
           And the 'closeAllItems' button in the dock widget 'GUI Item Flags' is pressed
           And the 'openReopenA' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Reopen Viewer (Object A)' exists
          And the mdi tab 'Reopen Viewer (Object A)' is focused
          And the widget of type 'QLabel' with the inscription 'data: Object A' exists
          # reopening with object B reuses the tab and applies the new data
         When the 'openReopenB' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Reopen Viewer (Object B)' exists once
         But the mdi tab 'Reopen Viewer (Object A)' does not exist
          And the mdi tab 'Reopen Viewer (Object B)' is focused
          And the widget of type 'QLabel' with the inscription 'data: Object B' exists
          # reopening with object A again
         When the 'openReopenA' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Reopen Viewer (Object A)' exists once
          And the mdi tab 'Reopen Viewer (Object A)' is focused
          And the widget of type 'QLabel' with the inscription 'data: Object A' exists


    Scenario: Opening a viewer with a shared id focuses the already open tab

        Given GTlab is running
         When the dock widget 'GUI Item Flags' is opened
           And the 'closeAllItems' button in the dock widget 'GUI Item Flags' is pressed
           And the 'openSharedA' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Shared Viewer (Object A)' exists
          And the mdi tab 'Shared Viewer (Object A)' is focused
          And the widget of type 'QLabel' with the inscription 'data: Object A' exists
          # the viewer does not reopen, therefore object B is refused and only
          # the existing tab gets the focus
         When the 'openSharedB' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Shared Viewer (Object B)' does not exist
          And the mdi tab 'Shared Viewer (Object A)' exists once
          And the mdi tab 'Shared Viewer (Object A)' is focused
          And the widget of type 'QLabel' with the inscription 'data: Object A' exists


    Scenario: Viewers that allow multiple instances are opened side by side

        Given GTlab is running
         When the dock widget 'GUI Item Flags' is opened
           And the 'closeAllItems' button in the dock widget 'GUI Item Flags' is pressed
           And the 'openMultipleA' button in the dock widget 'GUI Item Flags' is pressed
           And the 'openMultipleB' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Multi Item Viewer (Object A)' exists once
          And the mdi tab 'Multi Item Viewer (Object B)' exists once
          And the mdi tab 'Multi Item Viewer (Object B)' is focused
          # closing the current tab keeps the other instance alive
         When the current mdi tab is closed
        Then the mdi tab 'Multi Item Viewer (Object B)' is closed
          And the mdi tab 'Multi Item Viewer (Object A)' exists
         When the 'openMultipleB' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Multi Item Viewer (Object B)' exists
          And the mdi tab 'Multi Item Viewer (Object B)' is focused
          # closing all viewers empties the tab bar
         When the 'closeAllItems' button in the dock widget 'GUI Item Flags' is pressed
        Then no mdi tab is open


    Scenario: A viewer without a data object is opened once and refocused

        Given GTlab is running
         When the dock widget 'GUI Item Flags' is opened
           And the 'closeAllItems' button in the dock widget 'GUI Item Flags' is pressed
           And the 'openFreeViewer' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Free Viewer' exists
          And the mdi tab 'Free Viewer' is focused
         When the 'openFreeViewer' button in the dock widget 'GUI Item Flags' is pressed
        Then the mdi tab 'Free Viewer' exists once
          And the mdi tab 'Free Viewer' is focused
         When the current mdi tab is closed
        Then the mdi tab 'Free Viewer' is closed
          And no mdi tab is open
