<?xml version="1.0" encoding="UTF-8"?>
<!--
  fixture-header-section.xsl - the fixture's section main.header_section (Krate Demo Phase 17 FR-056, plan 9.2, T081).
  Identity transform plus one view, right after main.about_tab and beside the two tabs. The same sheet serves
  apps/krate-demo/fixture-plugin/resources/editor.uidesc and resources/probe/editor.uidesc.

  Apply:  pwsh -File specs/krate-demo-phase17/evidence/xslt/apply.ps1
-->
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">

  <xsl:output method="xml" encoding="UTF-8" indent="no"/>

  <xsl:template match="@*|node()">
    <xsl:copy>
      <xsl:apply-templates select="@*|node()"/>
    </xsl:copy>
  </xsl:template>

  <xsl:template match="view[@custom-view-name='main.about_tab']">
    <xsl:copy-of select="."/>
    <xsl:text>&#10;    </xsl:text>
    <view class="CView" custom-view-name="main.header_section" origin="270, 10" size="320, 24"/>
  </xsl:template>

</xsl:stylesheet>
