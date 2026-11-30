<?xml version="1.0" encoding="UTF-8"?>
<!--
  disrumpo-zoom.xsl - the Disrumpo editor zoom dropdown (specs/ui-zoom/plan.md section 7.8; ruled by the user
  2026-11-29). Identity transform for everything else.

    Header (template "editor", container origin "0, 0", size "1000, 50"):
      1. the "Disrumpo" title label narrows 200 -> 110 (its text ends near x 125);
      2. a "Zoom" label (130, 5, 60 x 15) above the ZoomMenu dropdown (130, 23, 60 x 20), styled like the header's
         Bands / OS Max label and menu. No control-tag, no session-tag (the steps come from the code; zoom is no
         parameter). Nothing else moves.

  Apply (one run; see specs/ui-zoom/plan.md step P.1):
    npx xslt3 -xsl:specs/ui-zoom/xslt/disrumpo-zoom.xsl -s:plugins/disrumpo/resources/editor.uidesc
              -o:F:/tmp/ui-zoom/disrumpo/editor.uidesc
    node specs/ui-zoom/xslt/splice-block.js <uidesc> <xslt-out> <spliced>
         '<view class="CTextLabel" origin="20, 10"' '<view custom-view-name="ZoomMenu"'
-->
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" indent="no" encoding="UTF-8"/>

  <xsl:template match="@*|node()">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
  </xsl:template>

  <xsl:template match="template[@name='editor']/view[@origin='0, 0' and @size='1000, 50']
                       /view[@class='CTextLabel' and @title='Disrumpo']">
    <xsl:copy>
      <xsl:for-each select="@*">
        <xsl:choose>
          <xsl:when test="name() = 'size'"><xsl:attribute name="size" select="'110, 30'"/></xsl:when>
          <xsl:otherwise><xsl:copy/></xsl:otherwise>
        </xsl:choose>
      </xsl:for-each>
      <xsl:apply-templates select="node()"/>
    </xsl:copy>
    <xsl:text>&#10;      </xsl:text>
    <xsl:comment> Editor zoom (specs/ui-zoom): after the title, styled like Bands / OS Max </xsl:comment>
    <xsl:text>&#10;      </xsl:text>
    <view class="CTextLabel" origin="130, 5" size="60, 15" title="Zoom" font="small-font" font-color="text-secondary"
          text-alignment="center" mouse-enabled="false"/>
    <xsl:text>&#10;      </xsl:text>
    <view custom-view-name="ZoomMenu" class="COptionMenu" origin="130, 23" size="60, 20" font="value-font"
          font-color="text-primary" back-color="panel" frame-color="border"
          tooltip="Editor zoom: 100 to 200 %. Remembered on this computer, not saved with the project."/>
  </xsl:template>
</xsl:stylesheet>
