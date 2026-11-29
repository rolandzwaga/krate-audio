<?xml version="1.0" encoding="UTF-8"?>
<!--
  seraphis-zoom.xsl - the Seraphis editor zoom dropdown (specs/ui-zoom/plan.md section 7.4; ruled by the user
  2026-11-29). Identity transform for everything else.

    Header: the loose root children of template "editor" at y < 32 (editor.uidesc "2. HEADER"). Every header control
    is "label + control" and the row is packed edge to edge, so it is re-packed:
      1. a "Zoom" label (118, 9, 28 x 14) and the ZoomMenu dropdown (148, 7, 50 x 18) follow the SERAPHIS wordmark,
         styled like the Voices menu. No control-tag, no session-tag: SeraphisEditSubController only claims controls
         with a session-tag, and zoom is no parameter;
      2. (x, width): wordmark 12, 112 -> 100 | Gain label 130 -> 206 | Gain slider 162 -> 238, 110 -> 80 |
         Voices label 284 -> 328 | Voices menu 326 -> 370, 56 -> 50 | Limit 394 -> 430, 70 -> 60 |
         Seed label 472 -> 498 | Seed menu 506 -> 532 | Atmos Frz 578 -> 598, 88 -> 80 |
         Aether Frz 670 -> 682, 90 -> 80 | Spec Frz 764 -> 766, 88 -> 80. The version label (854) and PRESETS (898)
         stay. Only the header bindings move: the drawer's second freeze bindings are not root children.

  Apply (one run of sibling elements; see specs/ui-zoom/plan.md step P.1):
    npx xslt3 -xsl:specs/ui-zoom/xslt/seraphis-zoom.xsl -s:plugins/seraphis/resources/editor.uidesc
              -o:F:/tmp/ui-zoom/seraphis/editor.uidesc
    node specs/ui-zoom/xslt/splice-block.js <uidesc> <xslt-out> <spliced>
         '<view class="CTextLabel" title="SERAPHIS"' '<view class="CView" custom-view-name="PresetButton"'
-->
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" indent="no" encoding="UTF-8"/>

  <xsl:template match="@*|node()">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
  </xsl:template>

  <!-- A view moved to x = $x (y kept) and, when $w is given, resized to width $w (height kept). -->
  <xsl:template name="place">
    <xsl:param name="x"/>
    <xsl:param name="w" select="()"/>
    <xsl:copy>
      <xsl:for-each select="@*">
        <xsl:choose>
          <xsl:when test="name() = 'origin'">
            <xsl:attribute name="origin" select="concat($x, ', ', normalize-space(substring-after(., ',')))"/>
          </xsl:when>
          <xsl:when test="name() = 'size' and exists($w)">
            <xsl:attribute name="size" select="concat($w, ', ', normalize-space(substring-after(., ',')))"/>
          </xsl:when>
          <xsl:otherwise><xsl:copy/></xsl:otherwise>
        </xsl:choose>
      </xsl:for-each>
      <xsl:apply-templates select="node()"/>
    </xsl:copy>
  </xsl:template>

  <!-- 1. The wordmark, then the zoom label and dropdown. -->
  <xsl:template match="template[@name='editor']/view[@class='CTextLabel' and @title='SERAPHIS']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="12"/><xsl:with-param name="w" select="100"/></xsl:call-template>
    <xsl:text>&#10;&#10;    </xsl:text>
    <xsl:comment> Editor zoom (specs/ui-zoom): after the wordmark </xsl:comment>
    <xsl:text>&#10;    </xsl:text>
    <view class="CTextLabel" title="Zoom" origin="118, 9" size="28, 14" font="small-font" font-color="text-dim"
          transparent="true" text-alignment="left" mouse-enabled="false"/>
    <xsl:text>&#10;    </xsl:text>
    <view custom-view-name="ZoomMenu" class="COptionMenu" origin="148, 7" size="50, 18" font="label-font"
          font-color="text" frame-color="accent" back-color="track" fill-color="track" frame-width="1"
          transparent="false" style-3D-in="false" style-3D-out="false"
          tooltip="Editor zoom: 100 to 200 %. Remembered on this computer, not saved with the project."/>
  </xsl:template>

  <!-- 2. The rest of the header row. -->
  <xsl:template match="template[@name='editor']/view[@class='CTextLabel' and @title='Gain']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="206"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="template[@name='editor']/view[@control-tag='MasterGain']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="238"/><xsl:with-param name="w" select="80"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="template[@name='editor']/view[@class='CTextLabel' and @title='Voices']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="328"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="template[@name='editor']/view[@control-tag='Polyphony']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="370"/><xsl:with-param name="w" select="50"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="template[@name='editor']/view[@control-tag='SoftLimit']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="430"/><xsl:with-param name="w" select="60"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="template[@name='editor']/view[@class='CTextLabel' and @title='Seed']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="498"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="template[@name='editor']/view[@control-tag='Seed']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="532"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="template[@name='editor']/view[@control-tag='AtmosFreeze']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="598"/><xsl:with-param name="w" select="80"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="template[@name='editor']/view[@control-tag='AetherFreeze']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="682"/><xsl:with-param name="w" select="80"/></xsl:call-template>
  </xsl:template>
  <xsl:template match="template[@name='editor']/view[@control-tag='FxSpectralFreeze']">
    <xsl:call-template name="place"><xsl:with-param name="x" select="766"/><xsl:with-param name="w" select="80"/></xsl:call-template>
  </xsl:template>
</xsl:stylesheet>
